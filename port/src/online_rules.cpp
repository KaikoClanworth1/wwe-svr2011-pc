// Online PORT RULES - see online_rules.h.
//
// The CREATE SESSION screen (class vtable 0x82023D50: made by sub_824EAD88,
// freed by sub_824EBB78 when the session is created): sub_824EBFF0 runs each
// frame of its life, sub_824EAAF8 twice a frame while it is on top (once
// while the MATCH TYPE list is open over it). The match picked in the game's
// MATCH TYPE list is the rule the screen reads its name for (the rule-name
// helper sub_824CCB38, called from 0x824EB3B8 as the screen is made and when
// the list returns). The lobby panel shows while a session's port rules are
// set and no CREATE SESSION is up.
// (Found by tracing: docs/MATCH_TYPES_RESEARCH.md.)
#include "online_rules.h"

#include "arena_mods.h"
#include "backstage_choice.h"
#include "online_access.h"
#include "online_rooms.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cfloat>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include <imgui.h>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/ui/imgui_dialog.h>

#include "generated/default/svr2011_init.h"
#include "match_hud.h"
#include "match_types.h"
#include "frame_rate.h"
#include "p2p.h"
#include "util.h"

namespace {

using svr2011::NowMs;

enum Mode : uint32_t { kNone = 0, kWeapons = 1, kStages = 2, kTablesLadders = 3, kWeaponsInside = 4, kMystery = 5, kGauntletElim = 6, kSlobber = 7, kRoof = 8, kBackstage = 9, kRumbleSize = 10, kAccess = 11 };
struct Option {
  Mode mode;
  int set;
  const char* name;
  const char* about;
  int room = -1;  // (a backstage mod's row, online_rooms.h: with BACKSTAGE of that row's own area)
};
constexpr Option kOff{kNone, 0, "NONE", "The match as the game has it."};
constexpr Option kWe{kWeapons, 0, "WEAPONS EVERYWHERE", "Extreme Rules with weapons lying in and around the ring."};
constexpr Option kStage[] = {
    {kStages, 0, "THREE STAGES: NORMAL / FCA / LMS", "First to two falls: Normal, Falls Count Anywhere, Last Man Standing."},
    {kStages, 1, "THREE STAGES: NORMAL / BLOOD / FINISHER", "First to two falls: Normal, First Blood, Finishers."},
    {kStages, 2, "THREE STAGES: NORMAL / LMS / SUBMISSION", "First to two falls: Normal, Last Man Standing, Submission."},
    {kStages, 4, "THREE STAGES: CELL BLOOD / LMS / SUB", "Inside the cell: First Blood, Last Man Standing, Submission."},
    {kStages, 5, "THREE STAGES: TABLE / LADDER / TABLE", "First to two falls: Table, Ladder (the prize), Table."},
    {kStages, 3, "THREE STAGES: TABLE / TLC / LADDER", "First to two falls: Table, TLC (the prize), Ladder (the prize)."}};
constexpr Option kTl{kTablesLadders, 0, "TABLES & LADDERS", "Tables, ladders and chairs lying inside the cell."};
constexpr Option kInside{kWeaponsInside, 0, "WEAPONS INSIDE", "Chairs and other weapons lying in the ring."};
constexpr Option kMysteryOpt{kMystery, 0, "MYSTERY OPPONENT",
                             "A hidden CPU superstar fills the last slot - revealed at their entrance."};
constexpr const char* kMysteryName = "MYSTERY OPPONENT";
constexpr Option kGeOpt{kGauntletElim, 0, "GAUNTLET ELIMINATOR",
                        "Two start; four CPU entrants come in one a minute. Last one standing wins."};
constexpr Option kRoofOpt{kRoof, 0, "START ON THE ROOF", "The match starts on top of the cell: no pins up there."};
constexpr Option kSkOpt{kSlobber, 0, "SLOBBER KNOCKER",
                        "You two as a team against a line of CPU opponents, one at a time, until one of you is beaten."};

// BACKSTAGE (suggestion 5cdfab): the 7 areas of TWO ON TWO -> BACKSTAGE (rules 0x70-0x76) for TRIPLE THREAT,
// FATAL-4-WAY, TAG TEAM TORNADO (0x09) and the 1 ON 2 HANDICAP tornado (0x0F) - the online lists have backstage only for one on one (type 5, 0x1B-0x21). Each
// area's name is the menu's (the TWO ON TWO -> BACKSTAGE row's label, match_types.h BackstageAreaLabel - read once
// as CREATE SESSION is made, below); "AREA n" when unknown.
constexpr uint32_t kBackstageFirst = 0x70, kBackstageAreas = 7, kBackstage1v1First = 0x1B;
char g_area_name[kBackstageAreas][64] = {"BACKSTAGE: AREA 1", "BACKSTAGE: AREA 2", "BACKSTAGE: AREA 3", "BACKSTAGE: AREA 4",
                                         "BACKSTAGE: AREA 5", "BACKSTAGE: AREA 6", "BACKSTAGE: AREA 7"};
std::atomic<bool> g_area_names_read{false};
std::mutex g_area_names_mutex;
// Read once, when the menu's rows are there (CREATE SESSION's own call; a lobby that names an area): the area rows' labels (string ids of the
// game's text: GM OFFICE ... PARKING LOT). The names stay where they are: Option points at them.
void ReadAreaNames() {
  if (g_area_names_read.load()) return;
  std::lock_guard lock(g_area_names_mutex);
  if (g_area_names_read.load()) return;
  struct Area {
    uint32_t id;
    const char* name;
  };
  static constexpr Area kAreas[] = {{0xA0D7, "GM OFFICE"},         {0xA0D8, "LOCKER ROOM A"},  {0xA0D9, "LOCKER ROOM B"},
                                    {0xA0DA, "LARGE LOCKER ROOM"}, {0xA0DB, "INTERVIEW AREA"}, {0xA0DC, "CATERING AREA"},
                                    {0xA0DD, "PARKING LOT"},       {0xA08B, "GM OFFICE"},      {0xA0AC, "PARKING LOT"}};
  bool any = false;
  for (uint32_t a = 0; a < kBackstageAreas; ++a) {
    const uint32_t id = svr2011::BackstageAreaLabel(kBackstageFirst + a);
    any = any || id;
    const char* name = nullptr;
    for (const Area& k : kAreas)
      if (k.id == id) name = k.name;
    if (name) std::snprintf(g_area_name[a], sizeof g_area_name[a], "BACKSTAGE: %s", name);
    if (id) REXLOG_INFO("online rules: backstage rule {:02X} - menu label {:X} ({})", kBackstageFirst + a, id, name ? name : "not known");
  }
  g_area_names_read = any;
}
// (0x09 TAG TEAM TORNADO - 2 on 2, everyone legal; 0x0F is the 1 ON 2 HANDICAP tornado: both played backstage on LAN 13 Dec)
bool OnlineBackstageRule(uint32_t rule) { return rule == 0x0D || rule == 0x0E || rule == 0x0F || rule == 0x09; }

// ROYAL RUMBLE's size (suggestion 5cdfab, part 2): the online Royal Rumble plays the 30-man rule 0x18 only; the
// other sizes are the game's own rules (0x14 10-MAN, 0x15 15-MAN, 0x16 20-MAN, 0x17 25-MAN - 15 / 25 are offline's
// restored rows, played natively). The set is the rule.
constexpr Option kRumbleSizes[] = {{kRumbleSize, 0x14, "10-MAN ROYAL RUMBLE", "Ten entrants: the players and CPU superstars."},
                                   {kRumbleSize, 0x15, "15-MAN ROYAL RUMBLE", "Fifteen entrants: the players and CPU superstars."},
                                   {kRumbleSize, 0x16, "20-MAN ROYAL RUMBLE", "Twenty entrants: the players and CPU superstars."},
                                   {kRumbleSize, 0x17, "25-MAN ROYAL RUMBLE", "Twenty-five entrants: the players and CPU superstars."}};
constexpr uint32_t kRumble30 = 0x18;

// The mode's normal matches (one on one, two on two, 3-man, 4-man) and
// their Extreme Rules ones; 6-man tag and handicap have no Extreme Rules
// rule (Weapons Everywhere plays them as they are).
constexpr uint32_t kNormal[] = {0x00, 0x03, 0x0D, 0x0E}, kExtreme[] = {0x4D, 0x4E, 0x4F, 0x50};

// The rooms of backstage mods (online_rooms.h): in ONE ON ONE - NORMAL, with the game's own BACKSTAGE areas there, and in the matches with more people
// that were played the same step by step (RoomsForMore). (Test aid SVR2011_TEST_ROOM_PEOPLE=1: in all of them)
bool OneOnOne(uint32_t rule) { return rule == 0x00 || (rule >= kBackstage1v1First && rule < kBackstage1v1First + kBackstageAreas); }
constexpr uint32_t kSixManTag = 0x08, kSixLike = 0x23;  // (6-MAN online: three against three; shaped as match_types.cpp's BACKSTAGE for six)
// 6-MAN's two other kinds, as in the offline BACKSTAGE submenus: in the set, over the area (each game's room code makes the teams and the holder).
// (2-2-2 twice: the partners are the room's game's own, and the host's room says which - a game without the room must make the same teams)
constexpr int kSixKinds = 4, kSixSym = 3;
constexpr const char* kSixKind[kSixKinds] = {"", " 2-2-2", " 10 MINUTES", " 2-2-2"};
constexpr const char* kSixAbout[kSixKinds] = {"", "Three teams of two: 1P and 3P, 2P and 4P, 5P and 6P (not the lobby's two sides). ",
                                     "Each for himself, 10 minutes: who beats the holder is the new one, the one at the end wins. ",
                                     "Three teams of two: 1P and 2P, 3P and 4P, 5P and 6P (not the lobby's two sides). "};
int AreaOf(uint32_t value) { return int(value & 0xFF); }
int SixKindOf(uint32_t value) { return int(value >> 8 & 0xFF); }
constexpr bool kRoomsThree = true, kRoomsFour = true, kRoomsTag = true, kRoomsSix = true;
bool RoomsForMore(uint32_t rule) {
  static const bool all = svr2011::EnvFlag("SVR2011_TEST_ROOM_PEOPLE");
  switch (rule) {
    case 0x0D: return all || kRoomsThree;  // (TRIPLE THREAT)
    case 0x0E: return all || kRoomsFour;   // (FATAL 4-WAY)
    case 0x09: return all || kRoomsTag;    // (TAG TEAM TORNADO)
    case kSixManTag: return all || kRoomsSix;
    case 0x0F: return all;  // (1 ON 2 HANDICAP: never played in a room)
    default: return false;
  }
}
bool RoomsFor(uint32_t rule) { return OneOnOne(rule) || RoomsForMore(rule); }

// (a player with a backstage mod looks for its areas here)
const char* BackstageText(uint32_t rule) {
  return svr2011::BackstageRows().empty() || RoomsForMore(rule) ? "A brawl backstage: no ring, no count-outs, anything goes."
                                          : "A brawl backstage: no ring, no count-outs, anything goes. No rooms from mods in this match.";
}

std::vector<Option> OptionsFor(uint32_t rule) {
  std::vector<Option> o{kOff};
  const bool normal = std::find(std::begin(kNormal), std::end(kNormal), rule) != std::end(kNormal);
  if (normal || rule == 0x08 || rule == 0x0F) {
    o.push_back(kWe);
    // (not NORMAL / BLOOD / FINISHER: a FIRST BLOOD fall froze the match - match_types.cpp SetsFor)
    for (int k : {0, 2}) o.push_back(kStage[k]);
    if (rule == 0x0D) o.push_back(kMysteryOpt);  // (TRIPLE THREAT: 2 players + the hidden CPU)
    if (rule == 0x08) o.push_back(kGeOpt);       // (6-MAN: 2 players + 4 CPU entrants)
    if (rule == 0x08) o.push_back(kSkOpt);       // (6-MAN: the 2 players against 4 CPUs in turn)
    if (OnlineBackstageRule(rule))
      for (uint32_t a = 0; a < kBackstageAreas; ++a)
        o.push_back({kBackstage, int(a), g_area_name[a], BackstageText(rule)});
  } else if (rule == kRumble30) {  // (ROYAL RUMBLE: NONE is the game's 30-man)
    for (const Option& r : kRumbleSizes) o.push_back(r);
  } else if (rule == 0x09) {  // (TAG TEAM TORNADO: its backstage areas)
    for (uint32_t a = 0; a < kBackstageAreas; ++a)
      o.push_back({kBackstage, int(a), g_area_name[a], BackstageText(rule)});
  } else if (rule >= 0x4D && rule <= 0x50) {
    o.push_back(kWe);
  } else if (rule >= 0x48 && rule <= 0x4B) {  // (TLC: the table / ladder sets, played in it)
    o.push_back(kStage[4]);  // (as the other PORT RULES options: not by the switch mods - both sides must agree)
    o.push_back(kStage[5]);
  } else if (rule >= 0x31 && rule <= 0x34) {
    o.push_back(kTl);  // (not the cell's BLOOD / LMS / SUB: its FIRST BLOOD fall froze the match)
    o.push_back(kRoofOpt);
  } else if ((rule >= 0x3C && rule <= 0x3F) || rule == 0x51) {
    o.push_back(kInside);
  }
  return o;
}
// The PORT RULES row's options: with the rooms this player can host with, last (their number grows while they are being checked).
std::vector<Option> RowOptions(uint32_t rule, std::string* note) {
  std::vector<Option> o = OptionsFor(rule);
  if (!RoomsFor(rule) || svr2011::BackstageRows().empty()) return o;
  static std::vector<std::pair<std::string, std::string>> text(svr2011::BackstageRows().size());  // (name, about: the overlay's thread only)
  const svr2011::OnlineRoomOffer offer = svr2011::OnlineRoomsToHost(!OneOnOne(rule));
  *note = offer.note;
  // (backstage access from the ring, by the same rooms: as in the match card's row, backstage_choice.h. ONE ON ONE - NORMAL for now)
  static std::vector<std::string> ways(size_t(svr2011::kBackstageChoices) + 1);
  for (int c = 1; rule == 0x00 && svr2011::OnlineAccessOffered() && c <= svr2011::kBackstageChoices; ++c) {
    const int row = svr2011::BackstageChoiceRow(c);
    if (row < 0 || std::find(offer.rows.begin(), offer.rows.end(), row) == offer.rows.end()) continue;
    if (ways[size_t(c)].empty()) ways[size_t(c)] = svr2011::OnlineAccessName(c);
    o.push_back({kAccess, c, ways[size_t(c)].c_str(),
                 "Go backstage from the ring. Every player needs the same file of these rooms installed; without it there is no way backstage.", row});
  }
  for (const int row : offer.rows) {
    auto& [name, about] = text[size_t(row)];
    const int area = svr2011::BackstageRows()[size_t(row)].area;
    if (name.empty()) name = svr2011::OnlineRoomName(row);
    about = "Every player needs the same file of these rooms installed. Without it the match is played in " + svr2011::OnlineAreaName(area) + ".";
    o.push_back({kBackstage, area, name.c_str(), about.c_str(), row});
  }
  static std::vector<std::pair<std::string, std::string>> six(2 * svr2011::BackstageRows().size());
  for (int kind = 1; rule == kSixManTag && kind < 3; ++kind)
    for (const int row : offer.rows) {
      auto& [name, about] = six[size_t(row) * 2 + size_t(kind - 1)];
      const int area = svr2011::BackstageRows()[size_t(row)].area;
      if (name.empty()) {  // ("HCTP 2-2-2: ARENA BACK ENTRANCE (HCTP)", as the offline submenu's name)
        name = svr2011::OnlineRoomName(row);
        name.insert(std::min(name.find(':'), name.size()), kSixKind[kind]);
      }
      const int hctp = svr2011::BackstageRows()[size_t(row)].hctp;
      const int sent = kind == 1 && hctp >= 100 && hctp < 200 ? kSixSym : kind;
      about = std::string(kSixAbout[sent]) + "Every player needs the same file of these rooms installed. Without it the match is played in " + svr2011::OnlineAreaName(area) + ".";
      o.push_back({kBackstage, area | sent << 8, name.c_str(), about.c_str(), row});
    }
  return o;
}
uint32_t Value(const Option& o) { return o.mode == kNone ? 0 : uint32_t(o.mode) << 16 | uint32_t(o.set); }

std::atomic<int64_t> g_cs_at{0};                  // ms: CREATE SESSION last on top
std::atomic<bool> g_cs_alive{false};             // CREATE SESSION exists
std::atomic<int> g_cs_calls{0};                  // sub_824EAAF8 calls this frame
std::atomic<uint32_t> g_cs_rule{~0u};             // the match picked on CREATE SESSION
std::atomic<int> g_choice{0};                     // its row's option (index)
std::atomic<int> g_step{0};                       // presses / clicks to apply (-1 / +1)
uint32_t g_set_value = ~0u;                       // last given to SetPortRules
int g_set_room = -2;                              // ... and to OnlineRoomPick
uint16_t g_last_buttons = 0;

bool CreateSessionShown() { return NowMs() - g_cs_at.load() < 300; }

// The picked match (CREATE SESSION's name read).
uint32_t PickedRule() { return g_cs_rule.load(); }
std::string Describe(uint32_t value) {
  for (uint32_t rule : {0x00u, 0x31u, 0x3Cu, 0x0Du, 0x08u, 0x48u, 0x18u, 0x09u})
    for (const Option& o : OptionsFor(rule))
      if (Value(o) == value) return o.name;
  return "UNKNOWN";
}

// The row, the lobby panel; the choice handed to the session.
class Overlay final : public rex::ui::ImGuiDialog {
 public:
  explicit Overlay(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 private:
  bool shown_ = false;

 protected:
  void OnDraw(ImGuiIO& io) override {
    // (rule not known yet: NONE only; never in Ranked - its sessions carry no port rules)
    const bool row = CreateSessionShown() && !svr2011::P2PRanked().value_or(false);
    const uint32_t rule = PickedRule();
    if (row != shown_) {
      shown_ = row;
      REXLOG_INFO("online rules: the PORT RULES row {} (rule {:02X})", row ? "shown" : "hidden", rule);
    }
    if (row) {
      std::string note;  // (why some rooms aren't offered)
      const std::vector<Option> options = RowOptions(rule, &note);
      int choice = std::clamp(g_choice.load(), 0, int(options.size()) - 1);
      if (const int step = g_step.exchange(0); step && options.size() > 1)
        choice = (choice + step + int(options.size())) % int(options.size());
      if (options.size() == 1) choice = 0;
      static const std::string test_room = svr2011::Upper(svr2011::Env("SVR2011_TEST_ROOM_PICK"));  // (test aid: this room, by its row= name)
      if (!test_room.empty() && !choice)
        for (size_t i = 0; i < options.size() && !choice; ++i)  // (6-MAN: the plain one of the room's three)
          if (options[i].room >= 0 && svr2011::Upper(svr2011::BackstageRows()[size_t(options[i].room)].label) == test_room) choice = int(i);
      static const int test_access = std::atoi(svr2011::Env("SVR2011_TEST_ACCESS_PICK").c_str());  // (test aid: this access, 1 to 4)
      if (test_access && !choice)
        for (size_t i = 0; i < options.size(); ++i)
          if (options[i].mode == kAccess && options[i].set == test_access) choice = int(i);
      g_choice = choice;
      const Option& o = options[size_t(choice)];
      const svr2011::HudRowHits hits = svr2011::DrawHudRow(
          io.DisplaySize.x, io.DisplaySize.y, 0.715f, options.size() > 1 ? "PORT RULES  LB/RB" : "PORT RULES", o.name,
          (o.mode == kBackstage && !svr2011::BackstageRows().empty()) || o.mode == kAccess ? o.about : o.mode == kNone ? note : "", "");  // (the other texts aren't drawn)
      // (mouse / touch: the arrows)
      if (ImGui::IsMouseClicked(0) && options.size() > 1) {
        const ImVec2 m = io.MousePos;
        const auto in = [&](const float (&r)[4]) { return m.x >= r[0] && m.x <= r[2] && m.y >= r[1] && m.y <= r[3]; };
        if (in(hits.left)) g_step = -1;
        if (in(hits.right)) g_step = 1;
      }
      const uint32_t value = Value(o);
      if (value != g_set_value || o.room != g_set_room) {
        g_set_value = value, g_set_room = o.room;
        svr2011::OnlineRoomPick(o.room);
        svr2011::SetPortRules(value);
        REXLOG_INFO("online rules: PORT RULES {} ({:08X}) for rule {:02X}", o.name, value, rule);
      }
      return;
    }
    if (!g_cs_alive.load() && !svr2011::InMatch() && !svr2011::P2PAtResults())
      if (const auto v = svr2011::PortRules(); v && *v) {
        std::string room, line;  // (a backstage mod's room: which, and whether everyone has it)
        const bool in_room = (Mode(*v >> 16) == kBackstage || (Mode(*v >> 16) == kAccess && svr2011::OnlineAccessOffered())) && svr2011::OnlineRoomLobby(&room, &line);
        if (const int kind = Mode(*v >> 16) == kBackstage ? SixKindOf(*v) : 0; in_room && kind > 0 && kind < kSixKinds)
          room.insert(std::min(room.find(':'), room.size()), kSixKind[kind]), line = kSixAbout[kind] + line;
        svr2011::DrawHudPanel(io.DisplaySize.x, io.DisplaySize.y, "PORT RULES", in_room ? room : Describe(*v), line);
        if (Mode(*v >> 16) == kMystery) MysteryCovers(io);
      }
  }

  // MYSTERY OPPONENT in the lobby: the hidden CPU's slot box (its portrait and
  // name come from its superstar) and, with the cursor on it, the SUPERSTAR
  // INFO panel get a "?" - the 3-slot (TRIPLE THREAT) layout; not while the
  // superstar list is open (states 5, 6).
  void MysteryCovers(ImGuiIO& io) {
    uint32_t state = 0, cursor = 0, lobby = 0;
    uint8_t* base = nullptr;
    if (!svr2011::OnlineLobbyView(&state, &cursor, &base, &lobby) || state == 5 || state == 6) return;
    const uint32_t slots = svr2011::OnlineLobbySlots(base, lobby);
    if (slots != 3) return;
    int hidden = -1;
    for (uint32_t j = 0; j < slots; ++j)
      if (svr2011::OnlineLobbyIsCpu(base, lobby, j)) hidden = int(j);  // (in a MYSTERY OPPONENT session every CPU is hidden)
    if (hidden < 0) return;
    const float w = io.DisplaySize.x, h = io.DisplaySize.y;
    const float gw = std::min(w, h * 16.0f / 9.0f), gh = gw * 9.0f / 16.0f, s = gh / 720.0f;
    const float ox = (w - gw) * 0.5f, oy = (h - gh) * 0.5f;
    auto P = [&](float fx, float fy) { return ImVec2(ox + fx * gw, oy + fy * gh); };
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImFont* font = ImGui::GetFont();
    auto cover = [&](ImVec2 a, ImVec2 b, const char* text, float size) {
      dl->AddRectFilled(a, b, IM_COL32(12, 12, 16, 255), 4 * s);
      dl->AddRect(a, b, IM_COL32(235, 235, 240, 255), 4 * s, 0, 2 * s);
      const ImVec2 z = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
      dl->AddText(font, size, ImVec2((a.x + b.x - z.x) * 0.5f, (a.y + b.y - z.y) * 0.5f), IM_COL32(255, 255, 255, 255), text);
    };
    // (the slot boxes: 1P top, 2P left, 3P right)
    constexpr float kBox[3][4] = {{0.348f, 0.218f, 0.652f, 0.336f}, {0.161f, 0.383f, 0.466f, 0.501f}, {0.534f, 0.383f, 0.838f, 0.501f}};
    const float* k = kBox[hidden];
    cover(P(k[0], k[1]), P(k[2], k[3]), "? MYSTERY OPPONENT", 26 * s);
    if (cursor == uint32_t(hidden)) cover(P(0.129f, 0.593f), P(0.873f, 0.843f), "?", 80 * s);
  }
};

}  // namespace

namespace svr2011 {

void InstallOnlineRulesOverlay(rex::ui::ImGuiDrawer* drawer) { new Overlay(drawer); }

std::string OnlineAreaName(int area) {
  if (area < 0 || uint32_t(area) >= kBackstageAreas) return "the game's own area";
  ReadAreaNames();
  std::lock_guard lock(g_area_names_mutex);
  return std::string(g_area_name[area]).substr(sizeof "BACKSTAGE: " - 1);
}

void OnlineRulesPad(uint16_t buttons) {
  const uint16_t pressed = buttons & ~g_last_buttons;
  g_last_buttons = buttons;
  if (!CreateSessionShown()) return;
  if (pressed & 0x0100) g_step = -1;  // LB
  if (pressed & 0x0200) g_step = 1;   // RB
}

// MYSTERY OPPONENT: the host fills the lobby's last vacant slot with a CPU
// (online_cpu.cpp: a stock superstar nobody has, its superstar block built
// and sent) - once: with a CPU in the lobby nothing is rolled again, and a
// joiner (early or late) gets the record. Every machine covers the CPU's
// slot (MysteryCovers).
void OnlineRulesLobby(PPCContext& ctx, uint8_t* base, uint32_t lobby) {
  const auto v = PortRules();
  if (!v) return;
  const uint32_t slots = OnlineLobbySlots(base, lobby);
  auto vacant_slot = [&](uint32_t j) {
    const uint8_t* rec = OnlineLobbyRecord(base, lobby, j);
    return (uint32_t(rec[0]) << 24 | uint32_t(rec[1]) << 16 | uint32_t(rec[2]) << 8 | rec[3]) < 5;
  };
  // GAUNTLET ELIMINATOR (6-MAN): slots 2-5 the CPU entrants - each vacant one
  // made a CPU once (a CPU slot is never rolled again); slots 0-1 the players.
  if (Mode(*v >> 16) == kGauntletElim || Mode(*v >> 16) == kSlobber) {  // (SLOBBER KNOCKER: the opponents, the same way)
    for (uint32_t j = 2; j < slots; ++j)
      if (vacant_slot(j)) {
        REXLOG_INFO("online rules: GAUNTLET ELIMINATOR - CPU entrant in slot {}", j);
        OnlineLobbyMakeCpu(ctx, base, lobby, j, nullptr);
      }
    return;
  }
  if (Mode(*v >> 16) != kMystery) return;
  int vacant = -1;
  for (uint32_t j = 0; j < slots; ++j) {
    const uint8_t* rec = OnlineLobbyRecord(base, lobby, j);
    // (a CPU there: rolled already - its record's names are the superstar's
    // once its block is built, so any CPU counts)
    if (OnlineLobbyIsCpu(base, lobby, j)) return;
    const uint32_t state = uint32_t(rec[0]) << 24 | uint32_t(rec[1]) << 16 | uint32_t(rec[2]) << 8 | rec[3];
    if (state < 5) vacant = int(j);
  }
  if (vacant < 0) return;  // (every slot taken by players)
  REXLOG_INFO("online rules: MYSTERY OPPONENT - the hidden CPU in slot {}", vacant);
  OnlineLobbyMakeCpu(ctx, base, lobby, uint32_t(vacant), kMysteryName);
}

OnlineRulesSetup OnlineRulesFor(uint32_t rule) {
  OnlineRulesSetup s;
  // (not while CREATE SESSION is up: the MATCH TYPE list sets up matches as it's browsed)
  if (g_cs_alive.load()) return s;
  const auto v = PortRules();
  if (!v || !*v) return s;
  const Mode mode = Mode(*v >> 16);
  const int set = int(*v & 0xFFFF);
  if (mode == kAccess && rule == 0x00 && svr2011::OnlineAccessOffered()) return s;  // (the match as it is; the way backstage comes with its arena: backstage_choice.cpp)
  bool valid = false;
  for (const Option& o : OptionsFor(rule)) valid = valid || (o.mode == mode && o.set == set && mode != kNone);
  valid = valid || (mode == kBackstage && RoomsFor(rule) && uint32_t(AreaOf(set)) < kBackstageAreas && SixKindOf(set) < (rule == kSixManTag ? kSixKinds : 1));  // (a backstage mod's room, or its area)
  if (!valid) {
    REXLOG_WARN("online rules: {:08X} doesn't fit rule {:02X} - played as it is", *v, rule);
    return s;
  }
  s.on = true;
  s.rule = rule;
  s.set = set;
  if (mode == kWeapons) {
    s.weapons = true;
    for (int i = 0; i < 4; ++i)
      if (rule == kNormal[i]) s.rule = kExtreme[i];  // (Weapons Everywhere: the Extreme Rules match)
  } else if (mode == kStages) {
    s.stages = true;
  } else if (mode == kMystery) {
    s.mystery = true;  // (the lobby's CPU is the opponent: nothing to change in the rule)
  } else if (mode == kRoof) {
    s.roof = true;  // (the cell's match itself: everyone on its roof at the bell, match_types.cpp)
  } else if (mode == kSlobber) {
    s.slobber = true;
    s.rule = 0x52;  // (the gauntlet, set up as SLOBBER KNOCKER: match_types.cpp)
  } else if (mode == kGauntletElim) {
    s.ge = true;
    s.rule = 0x52;  // (the gauntlet, set up as GAUNTLET ELIMINATOR: match_types.cpp)
  } else if (mode == kRumbleSize) {
    s.rule = uint32_t(set);  // (the Royal Rumble of that size: the game's own rule)
  } else if (mode == kBackstage) {
    const int area = AreaOf(set);
    s.backstage = area;
    if (rule == kSixManTag) s.six_sym = SixKindOf(set) == kSixSym, s.six = s.six_sym ? 1 : SixKindOf(set) ? SixKindOf(set) : 3;
    s.like = OneOnOne(rule) ? ~0u : rule == kSixManTag ? kSixLike : rule;
    s.rule = (OneOnOne(rule) ? kBackstage1v1First : kBackstageFirst) + uint32_t(area);  // (else the area's 2-on-2 rule, shaped like `rule`: match_types.cpp)
  } else {
    s.weapons = true;  // (Tables & Ladders, Weapons Inside: the structure's weapons)
  }
  REXLOG_INFO("online rules: {} - rule {:02X} played as {:02X}", Describe(*v), rule, s.rule);
  return s;
}

uint32_t OnlineCreateSessionRule() { return PickedRule(); }

}  // namespace svr2011

// ROYAL RUMBLE's size, the entrants: the lobby's number of people (+36) is its session's rule's - the 30-man's -, and
// the host's list (sub_828A4750: 30 entries at +0x2D49C, the players shuffled among CPUs), the CPUs' blocks, the match's
// people and their count all come from it: with only the rule changed, "10-MAN" had 30 wrestlers coming in (16 Dec LAN
// run). The chosen size here, on every game: the host before it makes the list, everyone while the start waits for the
// list (sub_828A4960, polled; the sizes have room for the 6 players a session can have).
namespace {
void SetRumbleEntrants(uint8_t* base, uint32_t lobby) {
  if (!lobby) return;
  // (each start's own size, the 30 too: a lobby object kept from a 10-MAN must not give the next session its 10. Both
  // callers are the Rumble lobby's only, sub_824EF138)
  const auto v = svr2011::PortRules();
  const uint32_t rule = v && Mode(*v >> 16) == kRumbleSize ? *v & 0xFFFF : kRumble30;
  const uint32_t size = rule == 0x14 ? 10 : rule == 0x15 ? 15 : rule == 0x16 ? 20 : rule == 0x17 ? 25 : 30;
  uint8_t* people = base + lobby + 36;
  const uint32_t now = uint32_t(people[0]) << 24 | uint32_t(people[1]) << 16 | uint32_t(people[2]) << 8 | people[3];
  if (now == size || (now != 10 && now != 15 && now != 20 && now != 25 && now != 30)) return;
  people[0] = people[1] = people[2] = 0, people[3] = uint8_t(size);
  REXLOG_INFO("online rules: the Royal Rumble has {} entrants (the lobby's {})", size, now);
}
}  // namespace

REX_EXTERN(__imp__sub_828A4750);
REX_HOOK_RAW(sub_828A4750) {
  SetRumbleEntrants(base, ctx.r3.u32);
  __imp__sub_828A4750(ctx, base);
}
REX_EXTERN(__imp__sub_828A4960);
REX_HOOK_RAW(sub_828A4960) {
  SetRumbleEntrants(base, ctx.r3.u32);
  __imp__sub_828A4960(ctx, base);
}

// CREATE SESSION made / freed.
REX_EXTERN(__imp__sub_824EAD88);
REX_HOOK_RAW(sub_824EAD88) {
  g_cs_rule = ~0u;  // (before: the screen reads its match's name as it's made)
  g_choice = 0;
  g_cs_alive = true;
  const uint32_t screen = ctx.r3.u32;
  __imp__sub_824EAD88(ctx, base);
  REXLOG_INFO("online rules: CREATE SESSION made (rule {:02X})", g_cs_rule.load());
  // Test aid SVR2011_TEST_SESSION_RULE=<hex rule> (e.g. 4B, a fatal 4-way TLC): the session's match as made - its
  // settings (screen +1176) +32, the rule MATCH TYPE sets; svrtest lan's scripted menus can't open that list
  // (a 4-slot lobby for CPU-slot tests - report 12ef81)
  if (const char* v = std::getenv("SVR2011_TEST_SESSION_RULE"); v && *v && screen) {
    auto rd = [&](uint32_t a) { const uint8_t* q = base + a; return uint32_t(q[0]) << 24 | uint32_t(q[1]) << 16 | uint32_t(q[2]) << 8 | q[3]; };
    if (const uint32_t settings = rd(screen + 1176)) {
      const uint32_t rule = uint32_t(std::strtoul(v, nullptr, 16));
      uint8_t* q = base + settings + 32;
      q[0] = uint8_t(rule >> 24), q[1] = uint8_t(rule >> 16), q[2] = uint8_t(rule >> 8), q[3] = uint8_t(rule);
      REXLOG_INFO("online rules: test - CREATE SESSION's match set to rule {:02X} (SVR2011_TEST_SESSION_RULE)", rule);
      g_cs_rule = rule;  // (and the PORT RULES row lists that rule's options: LB / RB pick one - a scripted test)
      // (and SVR2011_TEST_SESSION_KIND=<hex>: its kind, +20 - the MATCH TYPE row's, which a joiner's lobby counts its
      // slots by: 0D with 4B, as report 12ef81's session property 1000000D)
      // (=auto: the online type that has the rule in its list - the image's table of {type, list of {rule, 0, 0}, count}, match_types.cpp OnlineFirstBlood)
      if (const char* kv = std::getenv("SVR2011_TEST_SESSION_KIND"); kv && *kv) {
        uint32_t kind = uint32_t(std::strtoul(kv, nullptr, 16));
        if (std::string_view(kv) == "auto") {
          kind = rd(settings + 20);
          constexpr uint32_t kTypes = 0x82028A4C;
          for (uint32_t t = 0; t < 0x20; ++t) {
            const uint32_t list = rd(kTypes + t * 12 + 4), n = rd(kTypes + t * 12 + 8);
            if (rd(kTypes + t * 12) != t || list < 0x82000000 && !(list >= 0x40000000 && list < 0x80000000) || !n || n > 16) continue;
            for (uint32_t i = 0; i < n; ++i)
              if (rd(list + i * 12) == rule) kind = t;
          }
        }
        uint8_t* w = base + settings + 20;
        w[0] = uint8_t(kind >> 24), w[1] = uint8_t(kind >> 16), w[2] = uint8_t(kind >> 8), w[3] = uint8_t(kind);
        REXLOG_INFO("online rules: test - its kind set to {:02X} (SVR2011_TEST_SESSION_KIND)", kind);
      }
    }
  }
}
REX_EXTERN(__imp__sub_824EBB78);
REX_HOOK_RAW(sub_824EBB78) {
  g_cs_alive = false;
  __imp__sub_824EBB78(ctx, base);
}

// Each frame of CREATE SESSION: on top when sub_824EAAF8 ran twice since the last.
REX_EXTERN(__imp__sub_824EBFF0);
REX_HOOK_RAW(sub_824EBFF0) {
  if (g_cs_calls.exchange(0) >= 2) g_cs_at = NowMs();
  __imp__sub_824EBFF0(ctx, base);
}
REX_EXTERN(__imp__sub_824EAAF8);
REX_HOOK_RAW(sub_824EAAF8) {
  ++g_cs_calls;
  __imp__sub_824EAAF8(ctx, base);
}

// The game's rule-name helper (rule in r3): CREATE SESSION reads its match's
// name through it at 0x824EB3B8 - the match picked (as it's made, and again
// when the MATCH TYPE list returns).
REX_EXTERN(__imp__sub_824CCB38);
REX_HOOK_RAW(sub_824CCB38) {
  const bool cs = uint32_t(ctx.lr) == 0x824EB3B8 && g_cs_alive.load();
  if (cs) {
    const uint32_t rule = ctx.r3.u32;
    if (rule != g_cs_rule.exchange(rule)) {
      g_choice = 0;  // (another match: NONE again)
      REXLOG_INFO("online rules: CREATE SESSION match is rule {:02X}", rule);
    }
  }
  // (once, on CREATE SESSION's own call: the backstage areas' names - the menu's area rows' labels (string ids of the
  // game's text: GM OFFICE ... PARKING LOT); the rule records' own names (+60) are other texts and the rule-name helper
  // gave none for 0x70-0x76)
  if (cs) ReadAreaNames();
  // (ROYAL RUMBLE size: outside CREATE SESSION - the lobby's header, ... - the 30-man rule's name is the chosen size's;
  // the screens said "30-MAN ROYAL RUMBLE" over a 10-man match. Names only: the rule itself is switched at the set-up)
  if (!cs && ctx.r3.u32 == kRumble30 && !g_cs_alive.load())
    if (const auto v = svr2011::PortRules(); v && Mode(*v >> 16) == kRumbleSize && (*v & 0xFFFF) >= 0x14 && (*v & 0xFFFF) <= 0x17)
      ctx.r3.u64 = *v & 0xFFFF;
  __imp__sub_824CCB38(ctx, base);
}
