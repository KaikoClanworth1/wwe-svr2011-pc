// WWE SmackDown vs. Raw 2011 - Road to WrestleMania's Streak story ("vs Undertaker") played as a superstar mod.
//
// The story is for Created Superstars only: its select is a list menu of Create-a-Superstar slots (sort_filters.cpp
// keeps the game's lists there), and the story keeps the player as that CAW slot throughout - its saves, events and
// cutscenes. Here, in Road to WrestleMania, the MODS category of that list shows the superstar mods; picking one
// hands the story a CAW (the list's first) so it starts, and the new story remembers the mod (UserData/
// rtwm_streak.txt: the mod's folder and the CAW slot the story got - kept for CONTINUE). In its matches, the person
// who is that CAW becomes the mod (the match's people, test_match.cpp's hook: RtwmStreakPeople). Undertaker stays
// himself. The scenes with the player alone (the backstage walks) are the mod's too: the swap writes model kind 2 (a
// CAW's pick ends in 0 there, which no model pac has) and the story still finds its player by the CAW's id
// (sub_825344E0's hook) and numbers its people by it (sub_8253D008's). Picking a CAW plays the story as it is.

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <cctype>
#include <string>
#include <vector>

#include <fmt/format.h>
#include <imgui.h>
#include <rex/filesystem.h>
#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/memory.h>
#include <rex/ppc.h>
#include <rex/runtime.h>
#include <rex/ui/imgui_dialog.h>

#include "cae_mod_motions.h"
#include "fps_overlay.h"
#include "match_hud.h"
#include "big_roster.h"
#include "caller_nv.h"
#include "generated/default/svr2011_init.h"
#include "rtwm_streak.h"
#include "script_input.h"
#include "superstar_mods.h"
#include "../modmaker/svrfmt/bytes.h"

namespace svr2011 {
bool InRoadToWrestleMania();  // (menu_hooks.cpp: the main menu's last choice)
}

namespace {

using svrfmt::Rd32, svrfmt::RdF, svrfmt::Wr32, svrfmt::WrF;
void Wr16(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 8), p[1] = uint8_t(v); }
uint32_t g_solo_frames = 0;
// The swap in force: the story's player is the CAW (its person id, the save slot) but his character carries the
// mod's id - sub_825344E0 below finds him by either (0 / 0: none)
uint32_t g_swap_caw = 0, g_swap_id = 0, g_swap_person = 0;

std::filesystem::path StateFile() {
  std::filesystem::path dir = rex::filesystem::GetExecutableFolder() / "UserData";
  if (const char* v = std::getenv("SVR2011_USER_DATA"); v && *v) dir = v;
  return dir / "rtwm_streak.txt";
}

// The choice: the mod (its folder) and either the CAW slot the story was given (Sort -> MODS in the CAW list) or the mod's own
// roster id the story was started with (the MODS stop: rid), with the mod's base superstar for when the mod is gone.
struct Choice {
  std::string folder;
  int caw = -1;
  uint32_t rid = 0, base = 0;
};
Choice& State() {
  static Choice c = [] {
    Choice r;
    std::ifstream in(StateFile());
    std::string line;
    while (std::getline(in, line)) {
      if (line.rfind("mod=", 0) == 0) r.folder = line.substr(4);
      if (line.rfind("caw=", 0) == 0) r.caw = std::atoi(line.c_str() + 4);
      if (line.rfind("rid=", 0) == 0) r.rid = uint32_t(std::atoi(line.c_str() + 4));
      if (line.rfind("base=", 0) == 0) r.base = uint32_t(std::atoi(line.c_str() + 5));
    }
    if (!r.folder.empty() && r.caw >= 0) REXLOG_INFO("[svr2011] rtwm streak: plays as the mod {} (CAW slot {})", r.folder, r.caw);
    if (!r.folder.empty() && r.rid) REXLOG_INFO("[svr2011] rtwm streak: the story was started with the mod {} (id {})", r.folder, r.rid);
    return r;
  }();
  return c;
}
void Save(const Choice& c) {
  std::error_code ec;
  std::filesystem::create_directories(StateFile().parent_path(), ec);
  std::ofstream out(StateFile(), std::ios::trunc);
  out << "# Road to WrestleMania, the Streak story played as a superstar mod (the game writes this)\n";
  if (!c.folder.empty()) out << "mod=" << c.folder << "\n";
  if (!c.folder.empty() && c.caw >= 0) out << "caw=" << c.caw << "\n";
  if (!c.folder.empty() && c.rid) out << "rid=" << c.rid << "\nbase=" << c.base << "\n";
}

// The panel's and its notices' words by user_language (1 English, 3 German, 4 French, 5 Spanish, 6 Italian - as
// online_overlay.cpp's). No button is named: the game's own help bar shows the confirm button of the device in use.
struct PanelWords {
  uint32_t language;
  const char *none, *count_one, *count_many, *hint, *no_mods, *gone_base, *gone;
};
constexpr PanelWords kWords[] = {
    {1, "NO SUPERSTAR MODS INSTALLED", "1 SUPERSTAR MOD", "{} SUPERSTAR MODS", "PLAY THE STORY AS A SUPERSTAR MOD",
     "No superstar mods are installed.",
     "The superstar mod this story was started with isn't installed: the superstar it was made from plays.",
     "The superstar mod this story was started with isn't installed. Install it again, or start a new story."},
    {3, "KEINE SUPERSTAR-MODS INSTALLIERT", "1 SUPERSTAR-MOD", "{} SUPERSTAR-MODS", "DIE STORY MIT EINEM SUPERSTAR-MOD SPIELEN",
     "Es sind keine Superstar-Mods installiert.",
     "Der Superstar-Mod, mit dem diese Story begann, ist nicht installiert: Der Superstar, aus dem er gemacht wurde, spielt.",
     "Der Superstar-Mod, mit dem diese Story begann, ist nicht installiert. Installiere ihn wieder oder beginne eine neue Story."},
    {4, "AUCUN MOD DE SUPERSTAR INSTALL\xC3\x89", "1 MOD DE SUPERSTAR", "{} MODS DE SUPERSTAR", "JOUER L'HISTOIRE AVEC UN MOD DE SUPERSTAR",
     "Aucun mod de superstar n'est install\xC3\xA9.",
     "Le mod de superstar de cette histoire n'est pas install\xC3\xA9 : la superstar dont il est issu joue.",
     "Le mod de superstar de cette histoire n'est pas install\xC3\xA9. R\xC3\xA9installez-le ou commencez une nouvelle histoire."},
    {5, "NO HAY MODS DE SUPERSTAR INSTALADOS", "1 MOD DE SUPERSTAR", "{} MODS DE SUPERSTAR", "JUGAR LA HISTORIA CON UN MOD DE SUPERSTAR",
     "No hay mods de superstar instalados.",
     "El mod de superstar de esta historia no est\xC3\xA1 instalado: juega la superstar de la que se hizo.",
     "El mod de superstar de esta historia no est\xC3\xA1 instalado. Vuelve a instalarlo o empieza una historia nueva."},
    {6, "NESSUNA MOD DI SUPERSTAR INSTALLATA", "1 MOD DI SUPERSTAR", "{} MOD DI SUPERSTAR", "GIOCA LA STORIA CON UNA MOD DI SUPERSTAR",
     "Non ci sono mod di superstar installate.",
     "La mod di superstar di questa storia non \xC3\xA8 installata: gioca la superstar da cui \xC3\xA8 stata fatta.",
     "La mod di superstar di questa storia non \xC3\xA8 installata. Installala di nuovo o inizia una nuova storia."},
};
const PanelWords& Words() {
  const uint32_t language = rex::cvar::Query<uint32_t>("user_language");
  for (const PanelWords& w : kWords)
    if (w.language == language) return w;
  return kWords[0];
}

// The mod's id now (a mod keeps its id, slots.txt; 0: not installed / off).
uint32_t ModNow(const std::string& folder) {
  if (folder.empty()) return 0;
  for (uint32_t id : svr2011::SuperstarModIds(false))
    if (svr2011::SuperstarModFolder(id) == folder) return id;
  return 0;
}

uint32_t g_first_caw = 0;  // (the Streak list's first CAW slot: what the story gets for a mod)
bool g_cas_list = false;    // (the list shown is the Streak's - Create-a-Superstar slots)
// The select's last pick, for the new story (taken at its first people): the mod's folder, or "" for a CAW. Picks
// only browse until then - the select's own pick of its first entry as it opens too.
bool g_pending = false;
std::string g_pending_folder;
// The mod the cursor rests on (0: none) and where its pick is kept - the player's record +120, which holds the CAW
// slot for the story; the select's panel is shown the mod (sub_82466830 below).
uint32_t g_pick_mod = 0, g_pick_word = 0;
// A story chosen on the MODS stop, not started yet (rid 0: none): taken as the choice at the first people build that has him
Choice g_roster_pending;

}  // namespace

namespace svr2011 {

void RtwmCasList(uint32_t first_caw, bool on) {
  g_cas_list = on;
  if (on) g_first_caw = first_caw;
}

void RtwmStreakPeople(uint8_t* base, uint32_t match) {
  if (!InRoadToWrestleMania()) {
    g_roster_pending = Choice{};  // (Road to WrestleMania left: a choice that started nothing goes)
    return;
  }
  Choice& c = State();
  if (g_roster_pending.rid) {  // (a story chosen on the MODS stop: is this its start - his id among the people?)
    constexpr uint32_t kSlots0 = 432, kSlotSize0 = 2116, kNoPick0 = 51200;
    bool his = false;
    for (uint32_t i = 0; i < 6; ++i) {
      const uint32_t v = Rd32(base + match + kSlots0 + i * kSlotSize0 + 8);
      his |= v != kNoPick0 && v / 100 == g_roster_pending.rid;
    }
    // (a build without him - the story may open with a scene or a match of others - keeps it waiting; it goes at the next A on
    // the story select or when Road to WrestleMania is left: a CONTINUE of another story never writes it)
    if (his) {
      c = g_roster_pending;
      Save(c);
      g_roster_pending = Choice{};
      REXLOG_INFO("[svr2011] rtwm streak: a new story - {} (id {}), started from the MODS stop", c.folder, c.rid);
      return;  // (the mod is himself on his own id: nothing to swap)
    }
    static uint32_t said = 0;
    if (said++ < 3) REXLOG_INFO("[svr2011] rtwm streak: the MODS stop's {} (id {}) not among these people - still waiting", g_roster_pending.folder,
                                g_roster_pending.rid);
  }
  if (g_pending) {  // (a new story: the select's last pick)
    g_pending = false;
    g_pick_mod = 0;  // (the select is gone: its panel no longer shown the mod)
    if (g_pending_folder != c.folder || (!c.folder.empty() && c.caw != int(g_first_caw))) {
      c.folder = g_pending_folder, c.caw = c.folder.empty() ? -1 : int(g_first_caw), c.rid = 0, c.base = 0;
      Save(c);
      if (c.folder.empty()) REXLOG_INFO("[svr2011] rtwm streak: a new story with a CAW - played as it is");
      else REXLOG_INFO("[svr2011] rtwm streak: a new story - CAW slot {} plays as the mod {} in its matches", c.caw, c.folder);
    }
  }
  if (c.folder.empty() || (c.caw < 0 && !c.rid)) return;
  // (who the story's person is: the CAW slot, or the roster id the MODS stop started it with)
  const uint32_t who = c.rid ? c.rid : uint32_t(c.caw);
  uint32_t id = ModNow(c.folder);
  if (c.rid && id == c.rid) return;  // (the mod is still on that id: the story's man is himself)
  if (!id) {
    // (a story started from the MODS stop holds the mod's old id, which may now name nobody or another mod: the mod's base
    // superstar plays it, with a word on the screen - never somebody else without one)
    if (c.rid && c.base) id = c.base;
    static bool said = false;
    if (!said) {
      if (id) REXLOG_WARN("[svr2011] rtwm streak: the mod {} isn't installed (or is off) - its base superstar {} plays", c.folder, id);
      else REXLOG_WARN("[svr2011] rtwm streak: the mod {} isn't installed (or is off) - {}", c.folder, c.rid ? "id as saved" : "the CAW plays");
      if (c.rid) ShowNotice(id ? Words().gone_base : Words().gone, 8.0f);
      said = true;
    }
    if (!id) return;
  } else if (c.rid) {
    static bool said = false;
    if (!said) REXLOG_INFO("[svr2011] rtwm streak: the mod {} has id {} now (the story was started with {}) - he plays it", c.folder, id, c.rid);
    said = true;
  }
  constexpr uint32_t kSlots = 432, kSlotSize = 2116, kNoPick = 51200;
  uint32_t people = 0;
  for (uint32_t i = 0; i < 6; ++i) people += Rd32(base + match + kSlots + i * kSlotSize + 8) != kNoPick;
  if (people < 2) {  // (the player alone: a backstage walk - the mod plays it too)
    g_solo_frames = 1;  // (SVR2011_TEST_RTWM_WARP counts from here)
    static uint32_t said = 0;
    if (said++ < 3) REXLOG_INFO("[svr2011] rtwm streak: a scene with the player alone - the mod {} plays it", c.folder);
  }
  for (uint32_t i = 0; i < 6; ++i) {
    uint8_t* slot = base + match + kSlots + i * kSlotSize;
    const uint32_t v = Rd32(slot + 8);
    if (v == kNoPick || v / 100 != who) continue;
    // (the attire digit kept - the mod's attire 1 for the CAW's first - and the model kind always 2, a real
    // model's EMD "<id>x2": a CAW's pick ends in 0 in the solo scenes - the walk asked for '/EMD/00011100', which
    // no pac has, and the loader spun on its 0 bytes; in matches it ends in 2 already)
    static const bool kind0 = std::getenv("SVR2011_TEST_RTWM_KIND0") != nullptr;  // (test: the old digits - the 0-byte guard)
    Wr32(slot + 8, kind0 ? id * 100 + v % 100 : id * 100 + (v % 100) / 10 * 10 + 2);
    Wr16(slot + 54, id);
    g_swap_caw = who, g_swap_id = id, g_swap_person = i;
    REXLOG_INFO("[svr2011] rtwm streak: person {} - {} {} plays as {} (id {})", i, c.rid ? "the story's id" : "the CAW slot", who, c.folder, id);
  }
}

// Test aid: SVR2011_TEST_RTWM_ROUTE=x,z[;x,z...] (with SVR2011_TEST_RTWM_ROUTE_DELAY=<frames>, default 6000) - a real
// walk for hidden tests, on the scripted pad's left stick: from the walk's start on, it steers for each place in turn.
// The walk's camera turns as he goes, so the stick's angle is learnt from where the last push took him; when he stops
// against something it pushes aside for a moment. The game moves him, collision and all: only the stick is given.
// Walks after the first: their routes after a '|' ("w1 places|w2 places"), each started when the player stands at the
// walk's start again (the next walk's first frames).
static void RouteStick(uint8_t* base, uint32_t fighter, const char* routes) {
  static const uint32_t delay = [] { const char* v = std::getenv("SVR2011_TEST_RTWM_ROUTE_DELAY"); return v ? uint32_t(std::atoi(v)) : 6000u; }();
  static uint32_t armed = 0, leg = 0, tick = 0, stuck = 0, aside = 0, walk = 0;
  static float turn = 0, last_x = 0, last_z = 0, angle = 0;
  static bool done = false;
  const float x = RdF(base + fighter + 288), z = RdF(base + fighter + 296);
  static const std::vector<std::string> walks = [&] {
    std::vector<std::string> v;
    for (const char* p = routes;; ++p) {
      const char* e = std::strchr(p, '|');
      v.emplace_back(p, e ? size_t(e - p) : std::strlen(p));
      if (!e) break;
      p = e;
    }
    return v;
  }();
  if (done) {
    if (walk + 1 >= walks.size() || std::fabs(x - 86.7f) >= 3 || std::fabs(z + 440.1f) >= 3) return;
    ++walk, done = false, armed = 0, leg = 0, tick = 0, stuck = 0, aside = 0, turn = 0, angle = 0;
    REXLOG_INFO("[svr2011] rtwm: test - walk {}'s route", walk + 1);
  }
  const char* route = walks[walk].c_str();
  if (!armed) {
    // (the story's walk: at its start; a backstage brawl: anywhere)
    if ((std::fabs(x - 86.7f) < 3 && std::fabs(z + 440.1f) < 3) || base[0x82E3DE00] == 0x1B) armed = 1, last_x = x, last_z = z;
    return;
  }
  if (armed < delay) {
    ++armed;
    return;
  }
  const char* q = route;
  for (uint32_t i = 0; i < leg && q; ++i) q = std::strchr(q, ';'), q = q ? q + 1 : nullptr;
  float tx = 0, tz = 0;
  if (!q || std::sscanf(q, "%f,%f", &tx, &tz) < 2) {
    done = true;
    ScriptStickOverride(false, 0, 0);
    REXLOG_INFO("[svr2011] rtwm: test - the route's end, at {:.1f} {:.1f}", x, z);
    return;
  }
  if (std::hypot(tx - x, tz - z) < 8) {
    REXLOG_INFO("[svr2011] rtwm: test - route place {} reached ({:.1f} {:.1f})", leg, x, z);
    ++leg, stuck = 0, aside = 0;
    return;
  }
  if (++tick % 20 == 0) {
    const float dx = x - last_x, dz = z - last_z, moved = std::hypot(dx, dz);
    if (moved > 3 && !aside) turn = std::atan2(dz, dx) - angle;
    stuck = moved < 1.5f ? stuck + 1 : 0;
    last_x = x, last_z = z;
    if (stuck >= 3 && !aside) {
      aside = 3, stuck = 0;
      REXLOG_INFO("[svr2011] rtwm: test - stopped at {:.1f} {:.1f} on the way to place {}, pushing aside", x, z, leg);
    } else if (aside) {
      --aside;
    }
  }
  static uint32_t side = 0;
  if (aside == 3 && tick % 20 == 1) ++side;
  angle = std::atan2(tz - z, tx - x) - turn + (aside ? (side % 2 ? 1.75f : -1.75f) : 0.f);
  ScriptStickOverride(true, int16_t(std::cos(angle) * 32000), int16_t(std::sin(angle) * 32000));
}

void RtwmBeforeFrame(uint8_t* base) {
  static const bool pos_log = std::getenv("SVR2011_TEST_POS_LOG") != nullptr;
  static const char* warp = std::getenv("SVR2011_TEST_RTWM_WARP");
  static const char* route = std::getenv("SVR2011_TEST_RTWM_ROUTE");
  // (SVR2011_TEST_ROUTE_BACKSTAGE=1: the position log and the route in a backstage brawl too - a ported room's walks)
  static const bool backstage = std::getenv("SVR2011_TEST_ROUTE_BACKSTAGE") != nullptr;
  const bool in_brawl = backstage && base[0x82E3DE00] == 0x1B;
  if ((!pos_log && !warp && !route) || (!InRoadToWrestleMania() && !in_brawl)) return;
  constexpr uint32_t kChars = 0x82E3CC50;  // (the match's characters: hctp_room.cpp)
  const uint32_t f = Rd32(base + kChars);
  if (!f) return;
  static uint32_t frame = 0;
  if (pos_log && ++frame % 60 == 0) {
    constexpr uint32_t kCharCount = 0x82E3CD0C;
    std::string s;
    for (uint32_t i = 0; i < 8; ++i)
      if (const uint32_t c = Rd32(base + kChars + i * 4))
        s += fmt::format(" [{} {:08X} {:.1f} {:.1f} {:.1f} pick {} port {}]", i, c, RdF(base + c + 288), RdF(base + c + 292),
                         RdF(base + c + 296), Rd32(base + c + 80), Rd32(base + c + 1152));
    REXLOG_INFO("[svr2011] rtwm: characters {}:{}", Rd32(base + kCharCount), s);
  }
  if (route) RouteStick(base, f, route);
  // (SVR2011_TEST_RTWM_WARP_ANY=1: the warps start with any Road to WrestleMania scene's first frames, not only a
  // mod-played one - a stock story's backstage walk)
  static const bool any = std::getenv("SVR2011_TEST_RTWM_WARP_ANY") != nullptr;
  if (warp && any && !g_solo_frames && Rd32(base + 0x82E3CD0C) < 10) g_solo_frames = 1;
  if (!warp || !g_solo_frames) return;
  ++g_solo_frames;
  // (5 s in, then each next place of "x,z[,y];x,z..." 6 s later; each held for 10 frames, as hctp_room's doors)
  static const uint32_t kEvery = [] { const char* v = std::getenv("SVR2011_TEST_RTWM_WARP_EVERY"); return v ? uint32_t(std::atoi(v)) : 360u; }();  // (frames)
  constexpr uint32_t kAt = 300, kHeld = 10;
  if (g_solo_frames < kAt || (g_solo_frames - kAt) % kEvery >= kHeld) return;
  const uint32_t k = (g_solo_frames - kAt) / kEvery;
  const char* q = warp;
  for (uint32_t i = 0; i < k && q; ++i) q = std::strchr(q, ';'), q = q ? q + 1 : nullptr;
  if (!q) return;
  float x = 0, z = 0, y = RdF(base + f + 292);
  if (std::sscanf(q, "%f,%f,%f", &x, &z, &y) < 2) return;
  // The place is kept in more copies than the character's +288: its +0xF90 / +0xFD0, the root bones' matrices and
  // the walk's own controller (elsewhere in the heaps) - with +288 alone the player was back at the old place as
  // soon as he moved. A test aid, so plainly: every copy of the old place (x and z 8 bytes apart) in the game heaps,
  // found at the warp, is written. WARNING: test-only - the count grows each warp (14 -> 23 -> 42 in one walk: other
  // data matching by chance gets written too). Week 1's objective marker sits at about (-1, 340) (the entrance
  // stage); warping there or walking in from (-12, 330) did not start the next scene (23 Oct) - the walk asks none
  // of the event conditions (SVR2011_TEST_EVENT_LOG).
  static std::vector<uint32_t> copies;
  if ((g_solo_frames - kAt) % kEvery == 0) {
    const float ox = RdF(base + f + 288), oz = RdF(base + f + 296);
    copies.clear();
    for (uint32_t a = 0xA0000000; a < 0xB0000000; a += 4)  // (the game heaps)
      if (std::fabs(RdF(base + a) - ox) < 0.01f && std::fabs(RdF(base + a + 8) - oz) < 0.01f) copies.push_back(a);
    REXLOG_INFO("[svr2011] rtwm: test - fighter 0 put at {:.1f} {:.1f} {:.1f} (was {:.1f} {:.1f}; {} copies)", x, y, z, ox, oz,
                copies.size());
  }
  for (uint32_t a : copies) WrF(base + a, x), WrF(base + a + 4, y), WrF(base + a + 8, z);
}

}  // namespace svr2011

// A player's pick in a select list: sub_82732938(state, player, id). In Road to WrestleMania's CAW list (the
// Streak story) a mod is remembered and the story gets a CAW; a CAW picked plays the story as it is.
REX_EXTERN(__imp__sub_82732938);
REX_HOOK_RAW(sub_82732938) {
  const uint32_t id = ctx.r5.u32;
  static const bool log = std::getenv("SVR2011_TEST_PICK_LOG") != nullptr;
  if (log) REXLOG_INFO("[svr2011] pick: player {} id {:X} (rtwm {})", ctx.r4.u32, id, svr2011::InRoadToWrestleMania());
  svr2011::CaeNotePick(id);  // (CREATE AN ENTRANCE: the picked mod's own MOD: row - cae_mod_motions.cpp)
  g_pick_mod = 0;
  if (svr2011::InRoadToWrestleMania() && g_cas_list) {
    g_pending = true;
    g_pending_folder = svr2011::IsSuperstarMod(id) ? svr2011::SuperstarModFolder(id) : std::string();
    if (!g_pending_folder.empty()) {
      REXLOG_INFO("[svr2011] rtwm streak: {} picked - the story gets CAW slot {}, its matches the mod", g_pending_folder,
                  g_first_caw);
      // (the mod's id stored: the panel's picture is filled from it as the cursor moves; the CAW slot replaces it at
      // the end of the cursor's update - RtwmShowModEnd - before the story copies it)
      // (the record as the function finds it: state + its table [+13520] * 1352 + player * 204)
      g_pick_mod = id;
      g_pick_word = ctx.r3.u32 + Rd32(base + ctx.r3.u32 + 13520) * 1352 + ctx.r4.u32 * 204 + 120;
    }
  }
  __imp__sub_82732938(ctx, base);
}

// The select panel reads the player's pick (the record's +120) each frame. With a mod under the cursor the record
// holds the CAW slot the story gets, so the panel showed the CAW (DEFAULT / RAW / 78, 28 Oct): its readers are shown
// the mod while they run, the CAW slot put back after - the cursor's update (sub_82465038, mystery_opponent.cpp's
// hook), the "MODDED" badge's sub_82466830 (superstar_mods.cpp), sub_82465E88 and the text's sub_824678C8 (found with
// SVR2011_WATCH_ADDR + _READ). The story's own copy of the pick is taken outside them: with the mod's id left in +120
// the story began as the mod; with these it begins as the CAW slot.
namespace svr2011 {
bool RtwmShowModBegin(uint8_t* base) {
  const bool swap = g_pick_mod && g_pick_word && g_cas_list && InRoadToWrestleMania() &&
                    Rd32(base + g_pick_word) == g_first_caw;
  if (swap) Wr32(base + g_pick_word, g_pick_mod);
  return swap;
}
void RtwmShowModEnd(uint8_t* base, bool swapped) {
  if (swapped || (g_pick_mod && g_pick_word && g_cas_list && Rd32(base + g_pick_word) == g_pick_mod))
    Wr32(base + g_pick_word, g_first_caw);
}
}  // namespace svr2011
namespace {
template <void (*F)(PPCContext&, uint8_t*)>
void ShownTheMod(PPCContext& ctx, uint8_t* base) {
  const bool swapped = svr2011::RtwmShowModBegin(base);
  F(ctx, base);
  svr2011::RtwmShowModEnd(base, swapped);
}
}  // namespace
REX_EXTERN(__imp__sub_82466830);
REX_HOOK_RAW(sub_82466830) { ShownTheMod<__imp__sub_82466830>(ctx, base); }
REX_EXTERN(__imp__sub_82465E88);
REX_HOOK_RAW(sub_82465E88) { ShownTheMod<__imp__sub_82465E88>(ctx, base); }
// (name, brand and overall: sub_824678C8 and under it sub_82465728 / sub_824613E0 - with the others alone the panel
// had the mod's picture and badge over DEFAULT / 78)
REX_EXTERN(__imp__sub_824678C8);
REX_HOOK_RAW(sub_824678C8) { ShownTheMod<__imp__sub_824678C8>(ctx, base); }

// The story finds its player's character by his person id (sub_825344E0(id): the characters table, each one's
// person +80 -> sub_828B7028). That id is the CAW's; the character playing him is the mod's: without this the walk
// found no player (sub_82535018 -> 0) and crashed reading its +304 (sub_825484A0, 29 Oct).
REX_EXTERN(__imp__sub_825344E0);
REX_HOOK_RAW(sub_825344E0) {
  const uint32_t want = ctx.r3.u32;
  __imp__sub_825344E0(ctx, base);
  if (ctx.r3.u32 || !g_swap_id || !svr2011::InRoadToWrestleMania()) return;
  const uint32_t c = g_swap_person < 9 ? Rd32(base + 0x82E3CC50 + g_swap_person * 4) : 0;
  if (!c) return;
  const auto saved = ctx;
  ctx.r3.u64 = Rd32(base + c + 80);
  sub_828B7028(ctx, base);
  const uint32_t is = ctx.r3.u32;
  ctx = saved;
  if (want != g_swap_caw) {
    // (another person's id finds nobody: the game's own answer stands - logged)
    static uint32_t said = 0;
    if (said++ < 5)
      REXLOG_INFO("[svr2011] rtwm streak: no character for person id {} (the player's {} reads {})", int32_t(want),
                  g_swap_caw, is);
    return;
  }
  // (the swapped person's character - characters-table entry = person - whatever his id reads: the mod's id, its
  // base's (the mod's record is a copy of the base's), or another later on - JBL's walk read neither some seconds
  // in and crashed as before, 29 Oct)
  ctx.r3.u64 = c;
  static uint32_t said = 0;
  if (said < 4 && (said == 0 || (is != g_swap_id && is != svr2011::SuperstarModBase(g_swap_id)))) {
    ++said;
    REXLOG_INFO("[svr2011] rtwm streak: the story's player (CAW {}) is the mod's character (his id reads {})", want, is);
  }
}

// The scene numbers its people in sub_8253D008, from the person records' picks: the person whose id is the story's
// player (the CAW's) gets number 1 and those after him count on from there; with no such person they count from 0, and
// the walk loads each of its NPCs into the person its number names. The mod's pick there meant no player: the walk's
// first NPC - Chris Jericho, patrolling - was loaded into person 0, the player's own character, and drove him: straight
// through the walls to Jericho's path, then still (report 80a2a3, 31 Oct, one character too few). So for this one
// function the record holds the CAW's pick - everywhere else, the model's load first, it stays the mod's.
REX_EXTERN(__imp__sub_8253D008);
REX_HOOK_RAW(sub_8253D008) {
  uint8_t* key = nullptr;
  uint32_t was = 0;
  if (g_swap_id && g_swap_person < 9 && svr2011::InRoadToWrestleMania())
    if (const uint32_t table = Rd32(base + 0x82E3DDFC)) {
      uint8_t* k = base + table + 132 + g_swap_person * 52 + 16;
      if (Rd32(k) / 100 == g_swap_id) key = k, was = Rd32(k), Wr32(k, g_swap_caw * 100 + 2);
    }
  __imp__sub_8253D008(ctx, base);
  if (!key) return;
  Wr32(key, was);
  static uint32_t said = 0;
  if (said++ < 4)
    REXLOG_INFO("[svr2011] rtwm streak: the scene numbers its people with person {} as the CAW {} (his record: {})", g_swap_person,
                g_swap_caw, was);
}

// The walk's player events (sub_82548010, from sub_82538F68): each posts event type 8 - the player's person id (his
// character's +80, the pick, through sub_828B7028), a script-table value and his place - and the story's triggers
// (talk, push, the next scene's marker) wait for the CAW's id there. The mod's pick gave the mod's id (111 for JBL
// where the CAW walk gave 0): nothing answered (reports f7fa6f "can't talk or push", 80722f "the week 3 scene
// doesn't start"). As in sub_8253D008 above: for this one function the player's +80 holds the CAW's pick.
REX_EXTERN(__imp__sub_82548010);
REX_HOOK_RAW(sub_82548010) {
  // (research, SVR2011_TEST_RTWM_BUILD_LOG=1: each event's player pick as the function reads it - a CAW walk's and a
  // mod walk's compared)
  static const bool log = std::getenv("SVR2011_TEST_RTWM_BUILD_LOG") != nullptr;
  if (log && svr2011::InRoadToWrestleMania())
    if (const uint32_t c = Rd32(base + 0x82E3CC50); c >= 0x40000000u && !(c & 3))
      REXLOG_INFO("[svr2011] rtwm build: walk event, character 0 pick {} (swap {} -> CAW {})", Rd32(base + c + 80), g_swap_id,
                  g_swap_caw);
  uint8_t* pick = nullptr;
  uint32_t was = 0;
  if (g_swap_id && g_swap_person < 9 && svr2011::InRoadToWrestleMania())
    if (const uint32_t c = Rd32(base + 0x82E3CC50 + g_swap_person * 4); c >= 0x40000000u && !(c & 3))
      if (const uint32_t v = Rd32(base + c + 80); v / 100 == g_swap_id)
        pick = base + c + 80, was = v, Wr32(pick, g_swap_caw * 100 + v % 100);
  __imp__sub_82548010(ctx, base);
  if (!pick) return;
  Wr32(pick, was);
  static uint32_t said = 0;
  if (said++ < 4)
    REXLOG_INFO("[svr2011] rtwm streak: a walk event of the player as the CAW {} (his pick: {})", g_swap_caw, was);
}

// (research, SVR2011_TEST_RTWM_BUILD_LOG=1: each event sub_82548010 posts - sub_826AD168(queue, event) from
// 0x82548104: its type, the player id it carries, the table value)
REX_EXTERN(__imp__sub_826AD168);
REX_HOOK_RAW(sub_826AD168) {
  static const bool log = std::getenv("SVR2011_TEST_RTWM_BUILD_LOG") != nullptr;
  if (log && uint32_t(ctx.lr) == 0x82548104 && ctx.r4.u32)
    REXLOG_INFO("[svr2011] rtwm build: walk event posted - type {} player id {} value {:08X}", int32_t(Rd32(base + ctx.r4.u32)),
                int32_t(Rd32(base + ctx.r4.u32 + 4)), Rd32(base + ctx.r4.u32 + 8));
  __imp__sub_826AD168(ctx, base);
}

// (research, SVR2011_TEST_RTWM_BUILD_LOG=1: each build's entry and the characters' +80 after)
REX_EXTERN(__imp__sub_82195BA0);
REX_HOOK_RAW(sub_82195BA0) {
  static const bool log = std::getenv("SVR2011_TEST_RTWM_BUILD_LOG") != nullptr;
  const uint32_t r3 = ctx.r3.u32, entry = ctx.r4.u32;
  __imp__sub_82195BA0(ctx, base);
  if (!log) return;
  std::string chars;
  for (uint32_t i = 0; i < 3; ++i)
    if (const uint32_t c = Rd32(base + 0x82E3CC50 + i * 4)) chars += fmt::format(" {}:{:08X}+80={}", i, c, Rd32(base + c + 80));
  REXLOG_INFO("[svr2011] rtwm build: sub_82195BA0({:08X}, entry {:08X} pick {}) ->{}", r3, entry,
              entry ? Rd32(base + entry) : 0, chars);
}

// A backstage brawl from a walk (report 937351, 21 Nov: the mod played by the CPU): sub_8252E4A8 builds the brawl's
// people from the walk's picks (sub_8236A630) and gives the pad (its r26) only to the person whose id
// (sub_828B7028: pick / 100) is the story's player - the CAW's (its r27); the others get -1, the CPU (sub_828BB290's
// r6). The walk's person holds the mod's pick (23002), so the player was nobody: the mod was built as a CPU, and the
// player's follow-up after sub_828BC5E8 (sub_828B5AC0, found by the same id test) was skipped too. So in the builder
// the mod's person gets the player's pad (RtwmBrawlPad, from match_types.cpp's sub_828BB290 hook - his id stays the
// mod's: with the CAW's the brawl copied the CAW's record, DEFAULT and all), and the follow-up's test finds him.
namespace {
bool g_brawl_build = false;
bool BrawlOld() {
  static const bool old = std::getenv("SVR2011_TEST_RTWM_BRAWL_OLD") != nullptr;  // (test: the brawl as before - a CPU)
  return old;
}
}  // namespace
namespace svr2011 {
void RtwmBrawlPad(PPCContext& ctx) {
  constexpr uint32_t kBuilderCall = 0x8252E584;  // (sub_8252E4A8's call of sub_828BB290)
  if (!g_brawl_build || BrawlOld() || ctx.lr != kBuilderCall || ctx.r5.u32 != g_swap_id || ctx.r6.s32 != -1) return;
  // (r26 is the caller's saved register: a local of the recompiled function on Switch - caller_nv.h, and the
  // entry for 0x8252E580 in switch/svr2011_codegen.toml)
  ctx.r6.u64 = SVR_CALLER_NV(ctx, r26);  // (the builder's player pad, as the CAW would get)
  REXLOG_INFO("[svr2011] rtwm streak: the brawl's person {} (the mod {}) gets the player's pad {}", ctx.r4.u32, g_swap_id,
              ctx.r6.s32);
}
}  // namespace svr2011
REX_EXTERN(__imp__sub_8252E4A8);
REX_HOOK_RAW(sub_8252E4A8) {
  g_brawl_build = g_swap_id && svr2011::InRoadToWrestleMania();
  if (g_brawl_build) REXLOG_INFO("[svr2011] rtwm streak: a brawl from the walk - the mod {} is the story's player", g_swap_id);
  __imp__sub_8252E4A8(ctx, base);
  if (!g_brawl_build) return;
  g_brawl_build = false;
  // (the people as built: pick, slot -8 and slot -4's low bits (the pad) - the match screen 0x82EDEB48)
  if (const uint32_t m = Rd32(base + 0x82EDEB48)) {
    std::string s;
    for (uint32_t i = 0; i < 6; ++i) {
      const uint8_t* slot = base + m + 432 + i * 2116;
      if (Rd32(slot + 8) != 51200) s += fmt::format(" [{} pick {} -8 {} pad {}]", i, Rd32(slot + 8), slot[-8], slot[-4] & 7);
    }
    REXLOG_INFO("[svr2011] rtwm streak: the brawl's people:{}", s);
  }
}
// (the follow-up's id test, after sub_828BC5E8: the mod's id reads as the CAW's there only)
REX_EXTERN(__imp__sub_828B7028);
REX_HOOK_RAW(sub_828B7028) {
  constexpr uint32_t kFollowUpTest = 0x8252E5D4;
  const uint32_t lr = uint32_t(ctx.lr);
  __imp__sub_828B7028(ctx, base);
  if (g_brawl_build && !BrawlOld() && lr == kFollowUpTest && ctx.r3.u32 == g_swap_id) ctx.r3.u64 = g_swap_caw;
}


// ---- No Created Superstar (user 30 Dec: "fix the hole not being able to select a modded superstar in vs undertaker
// RTWM, without having made a created superstar"): the MODS stop below starts the story with the mod as a roster superstar.
namespace {
// The superstar mods the story can take: the men (the roster record's +208: 1 a Diva - the game's list has men only).
std::vector<uint32_t> MaleMods(const uint8_t* base) {
  std::vector<uint32_t> out;
  constexpr uint32_t kRecords = 0x82E407C0, kRecordSize = 260;
  for (uint32_t id : svr2011::SuperstarModIds(false)) {
    const uint32_t index = svr2011::RosterIndex(base, id);
    if (index < 1000 && base[svr2011::RosterEntry(kRecords, kRecordSize, index) + 208] != 1) out.push_back(id);
  }
  return out;
}
}  // namespace

// ---- The MODS panel (user 30 Dec: "add a custom icon there under created superstar for MODS for ease of use")
//
// The story select (its class's A: sub_8246ADA0(screen)): on VS. UNDERTAKER (screen +44 = 0) the first A opens its
// first column's wheel (+5692 = 1): +28 the row, 0 CREATED SUPERSTAR, the others superstars (+5696 + row x 4; R-Truth
// above, another below in the pictures); its per-frame input sub_8246B1F0 turns it. A on row 0 builds the list of CAWs
// (its menu at +5676; with none a box at +5748), on another row starts the story with that superstar at once. MODS is a
// stop of ours in that wheel, right under CREATED SUPERSTAR (Main, 30 Dec): from row 0 DOWN comes to MODS (the game never
// sees it), DOWN again goes on to the game's row 1, UP from row 1 comes back to MODS (the game turns to row 0 and MODS
// is drawn over it), UP again is CREATED SUPERSTAR. On MODS, LEFT / RIGHT choose among the men's superstar mods, and A
// starts the story with the one shown as the game does with its own row superstars (RtwmSelectA). Drawn in the overlay
// over the first column's middle panel, its size and its gold label, the mod's name on the label. With no men's
// superstar mod installed there's no stop: the wheel is the original's.
namespace {
std::atomic<const uint8_t*> g_panel_base{nullptr};
std::atomic<uint32_t> g_panel_screen{0}, g_panel_vtable{0};
std::atomic<int> g_panel_sel{0};      // (1: the wheel stands on MODS)
std::atomic<int> g_panel_mods{0};     // (how many men's superstar mods: read on the game's thread)
std::atomic<int> g_panel_click{0};    // (a click / tap on MODS: A given for that many readings)
std::atomic<int> g_up_pending{0};     // (UP from row 1: MODS once the game has turned to row 0)
// The men's superstar mods the stop offers (ids and names, read at the wheel's opening) and the one shown (LEFT / RIGHT)
std::mutex g_panel_mutex;
std::vector<uint32_t> g_panel_ids;
std::vector<std::string> g_panel_names;
std::atomic<int> g_panel_pick{0};
// A on the stop: the wheel's row 1 entry and row as they were, put back after the game's A (RtwmSelectADone)
uint32_t g_row1_was = 0, g_row_was = 0, g_restore_screen = 0;
constexpr uint32_t kWheelTable = 5696;  // (+5696 + row x 4: the row's superstar - sub_8246ADA0 at step 1, row != 0)
constexpr uint32_t kScreenStory = 44, kScreenRow = 28, kScreenStep = 5692, kScreenList = 5676, kScreenBox = 5748;

// Until A on a mod in its list is seen working (T1 on m40e, 30 Dec: the list opens, A on a mod does nothing), the stop and the hint are
// shown only with SVR2011_TEST_RTWM_MODS=1: players see the wheel as the game has it, and the CAW way is untouched.
constexpr bool kModsStop = true;  // (on since 30 Dec: on m41 and m42 the story started with a picked mod, who walked his first route)
bool ModsStopOn() {
  static const bool on = kModsStop || std::getenv("SVR2011_TEST_RTWM_MODS") != nullptr;
  return on;
}

// The wheel is up on VS. UNDERTAKER, nothing over it (any thread: reads only).
bool PanelShows() {
  if (!ModsStopOn()) return false;
  const uint8_t* base = g_panel_base.load(std::memory_order_acquire);
  const uint32_t s = g_panel_screen.load();
  if (!base || !s || !svr2011::InRoadToWrestleMania() || g_panel_mods.load() <= 0) return false;
  if (Rd32(base + s) != g_panel_vtable.load()) return false;  // (the screen is gone)
  return Rd32(base + s + kScreenStory) == 0 && Rd32(base + s + kScreenStep) == 1 && !Rd32(base + s + kScreenList) &&
         !Rd32(base + s + kScreenBox);
}
uint32_t WheelRow() {
  const uint8_t* base = g_panel_base.load(std::memory_order_acquire);
  const uint32_t s = g_panel_screen.load();
  return base && s ? Rd32(base + s + kScreenRow) : 0xFFFFFFFFu;
}
}  // namespace

// (the class's A: its screen noted - the wheel opens on the first; on the wheel, A on the MODS stop starts the mod's story)
namespace svr2011 {
void RtwmSelectA(uint8_t* base, uint32_t screen) {
  if (!screen || !InRoadToWrestleMania()) return;
  g_roster_pending = Choice{};  // (a new A on the select: a choice from before that started nothing goes)
  // (A on the wheel standing on MODS - the game's row 0, CREATED SUPERSTAR's A: the list it builds now is the mods')
  // The game starts the story at once with a ROSTER superstar on any row but 0 (+1064 = +5696 + row x 4: KOFI, R-TRUTH - W1, 30 Dec),
  // and a superstar mod is a roster superstar: for this one A the wheel stands on row 1 with the chosen mod in row 1's place - the
  // story as the game plays it with Kofi, no CAW and no stand-in. Both put back right after (RtwmSelectADone). (The first way - the CAS
  // list with a stand-in slot - opened the list, but A on a mod there was refused: T1 / T1b on m40e.)
  g_restore_screen = 0;
  if (g_panel_screen.load() == screen && g_panel_sel.load() == 1 && Rd32(base + screen + kScreenStep) == 1 &&
      Rd32(base + screen + kScreenRow) == 0 && PanelShows()) {
    uint32_t id = 0;
    std::string name;
    {
      std::lock_guard lock(g_panel_mutex);
      const size_t k = size_t(g_panel_pick.load());
      if (k < g_panel_ids.size()) id = g_panel_ids[k], name = g_panel_names[k];
    }
    if (id) {
      g_row_was = Rd32(base + screen + kScreenRow), g_row1_was = Rd32(base + screen + kWheelTable + 4);
      Wr32(base + screen + kScreenRow, 1), Wr32(base + screen + kWheelTable + 4, id);
      g_restore_screen = screen, g_panel_sel = 0;
      // (the story keeps the mod's id: rtwm_streak.txt keeps which mod that was, and his base superstar, for a CONTINUE after
      // the mod has gone or moved to another id - RtwmStreakPeople)
      // (written only once the story really starts with him - RtwmStreakPeople: a NO to "overwrite the saved story?" keeps the
      // saved story's choice, Main 30 Dec)
      g_roster_pending = Choice{};
      g_roster_pending.folder = SuperstarModFolder(id), g_roster_pending.rid = id, g_roster_pending.base = SuperstarModBase(id);
      g_pending = false;
      REXLOG_INFO("[svr2011] rtwm streak: MODS chosen on VS. UNDERTAKER - {} (id {}) starts the story as the game's own superstars do "
                  "(row 1 held {})", name, id, g_row1_was);
    }
  }
  g_panel_base.store(base, std::memory_order_release);
  g_panel_screen = screen, g_panel_vtable = Rd32(base + screen);
  {
    const std::vector<uint32_t> ids = MaleMods(base);
    constexpr uint32_t kRecords = 0x82E407C0, kRecordSize = 260;
    std::vector<std::string> names;
    for (uint32_t id : ids) {
      const uint32_t index = RosterIndex(base, id);
      const char* n = index < 1000 ? reinterpret_cast<const char*>(base + RosterEntry(kRecords, kRecordSize, index) + 34) : "";
      std::string t(n, strnlen(n, 32));
      for (char& c : t) c = char(std::toupper(uint8_t(c)));
      names.push_back(t.empty() ? fmt::format("MOD {}", id) : t);
    }
    std::lock_guard lock(g_panel_mutex);
    if (ids != g_panel_ids) g_panel_pick = 0;
    g_panel_ids = ids, g_panel_names = names;
    g_panel_mods = int(ids.size());
  }
  static const bool log = std::getenv("SVR2011_TEST_RTWM_PANEL_LOG") != nullptr;
  if (log)
    REXLOG_INFO("[svr2011] rtwm panel: A on {:08X} (vtable {:08X}) - story +44 {}, step +5692 {}, row +28 {}, list +5676 {:08X}, box +5748 {:08X}",
                screen, Rd32(base + screen), Rd32(base + screen + kScreenStory), Rd32(base + screen + kScreenStep),
                Rd32(base + screen + kScreenRow), Rd32(base + screen + kScreenList), Rd32(base + screen + kScreenBox));
}

void RtwmSelectADone(uint8_t* base, uint32_t screen) {
  if (!g_restore_screen || screen != g_restore_screen) return;
  g_restore_screen = 0;
  if (Rd32(base + screen) != g_panel_vtable.load()) return;  // (the screen is gone already)
  // (row 1's own superstar back at once - B, a refused story, a load error all find the wheel as the game had it; the row is
  // left at 1, as after the game's own A on KOFI, so whatever reads it later sees a roster superstar's story)
  Wr32(base + screen + kWheelTable + 4, g_row1_was);
}

// The screen's own input check, each frame (sub_8246B1F0(screen), its class's): on the wheel (+5692 = 1) it clears
// +5716 / +5720 / +5724 / +5728 and sets the one whose direction is in the screen's input word +64 (UP, DOWN, LEFT,
// RIGHT; the bits of +20's source - D-pad, left stick, right stick or both: the table at 0x82014470), returning 1;
// the wheel turns on +5716 / +5720. Every way in comes through here - D-pad, stick, keystroke or held repeat, the
// keyboard's keys and touch's pad - so the MODS stop is decided on these flags, after the game's own check. (T1 on m40d:
// DOWN taken out of pad 1's buttons, and the wheel turned all the same.)
REX_EXTERN(__imp__sub_8246B1F0);
REX_HOOK_RAW(sub_8246B1F0) {
  const uint32_t screen = ctx.r3.u32;
  __imp__sub_8246B1F0(ctx, base);
  if (!screen || screen != g_panel_screen.load() || !PanelShows()) return;
  constexpr uint32_t kUpFlag = 5716, kDownFlag = 5720;
  // (LEFT / RIGHT on the stop choose the mod. The game's check works them out at step 0 only - the story columns; at step 1 it stops
  // after UP / DOWN (T1c on m40f: no step) - so they're read here from the same input word +64 with the same masks: the table at
  // 0x82014470, 16 bytes a source (+20), +12 LEFT, +4 RIGHT. A step on the press, then every 8 checks while held, after 24.)
  if (g_panel_sel == 1) {
    const uint32_t source = Rd32(base + screen + 20);
    const uint32_t word = Rd32(base + screen + 64);
    const uint32_t masks = 0x82014470u + (source < 7 ? source : 0) * 16u;  // (0-6: D-pad, sticks and their mixes; 4 seen)
    const bool left = (word & Rd32(base + masks + 12)) != 0, right = (word & Rd32(base + masks + 4)) != 0;
    static int held = 0, was = 0;
    const int dir = right ? 1 : left ? -1 : 0;
    held = dir && dir == was ? held + 1 : 0;
    const bool step = dir && (dir != was || (held >= 24 && held % 8 == 0));
    was = dir;
    if (step) {
      const int n = g_panel_mods.load();
      if (n > 0) g_panel_pick = (g_panel_pick.load() + dir + n) % n;
      REXLOG_INFO("[svr2011] rtwm streak: MODS stop - mod {} of {}", g_panel_pick.load() + 1, n);
    }
  }
  const bool up = Rd32(base + screen + kUpFlag) != 0, down = Rd32(base + screen + kDownFlag) != 0;
  if (!up && !down) return;
  const uint32_t row = WheelRow();
  static const bool log = std::getenv("SVR2011_TEST_RTWM_PANEL_LOG") != nullptr;
  if (log)
    REXLOG_INFO("[svr2011] rtwm panel: input check - {} (input word +64 {:08X}, source +20 {}), wheel row {}, on MODS {}", up ? "UP" : "DOWN",
                Rd32(base + screen + 64), Rd32(base + screen + 20), row, g_panel_sel.load());
  const auto eat = [&](uint32_t flag) {
    Wr32(base + screen + flag, 0);
    if (!Rd32(base + screen + 5716) && !Rd32(base + screen + 5720) && !Rd32(base + screen + 5724) && !Rd32(base + screen + 5728)) ctx.r3.u64 = 0;
  };
  if (g_panel_sel == 1) {
    g_panel_sel = 0;
    if (up) {
      eat(kUpFlag);  // (back to CREATED SUPERSTAR: the game's row 0 still)
      REXLOG_INFO("[svr2011] rtwm streak: MODS stop left - UP, CREATED SUPERSTAR");
    } else {
      REXLOG_INFO("[svr2011] rtwm streak: MODS stop left - DOWN, the game's row 1");
    }
    return;
  }
  if (row == 0 && down) {
    eat(kDownFlag);
    g_panel_sel = 1;
    REXLOG_INFO("[svr2011] rtwm streak: MODS stop reached - DOWN from CREATED SUPERSTAR");
    return;
  }
  if (row == 1 && up) g_up_pending = 30;  // (the game's own UP to row 0, MODS when it gets there)
}

uint16_t RtwmModsPanelPad(uint16_t b) {
  constexpr uint16_t kA = 0x1000;
  static uint16_t was = 0;
  const uint16_t pressed = b & ~was;
  was = b;
  if (!PanelShows()) {
    g_panel_sel = 0, g_panel_click = 0, g_up_pending = 0;
    return b;
  }
  const uint32_t row = WheelRow();
  {  // (test aid, SVR2011_TEST_RTWM_PANEL_LOG=1: once a second while the wheel is up)
    static const bool log = std::getenv("SVR2011_TEST_RTWM_PANEL_LOG") != nullptr;
    static uint32_t n = 0;
    if (log && (n++ % 60 == 0 || pressed))
      REXLOG_INFO("[svr2011] rtwm panel: wheel row {}, on MODS {} (mods {}), pressed {:04X}", row, g_panel_sel.load(), g_panel_mods.load(), pressed);
  }
  if (const int p = g_up_pending.load(); p > 0) {
    if (row == 0) {
      g_panel_sel = 1, g_up_pending = 0;
      REXLOG_INFO("[svr2011] rtwm streak: MODS stop reached - UP from the game's row 1");
    } else {
      g_up_pending = p - 1;
    }
  }
  if (g_panel_sel == 1 && row != 0 && !g_up_pending.load()) g_panel_sel = 0;  // (the game turned without us)
  if (const int c = g_panel_click.load(); c > 0) {  // (a tap on MODS: A held for two readings - the game's A takes it)
    g_panel_click = c - 1;
    b |= kA;
  }
  return b;
}
}  // namespace svr2011

namespace {
// Wide spaced capitals in our menus' font (MatchHudFont: the menu pages' own), as the game's labels are set: each letter apart by
// `gap` of the size; `at` the middle of the line (centre) or its left (left).
// The length of the UTF-8 character starting at t[i] (1 for a stray byte): letters with accents are several bytes.
size_t CharLen(const std::string& t, size_t i) {
  const uint8_t c = uint8_t(t[i]);
  const size_t n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 1;
  return i + n <= t.size() ? n : 1;
}
ImVec2 SpacedSize(ImFont* f, float px, const std::string& t, float gap) {
  float w = 0, h = 0;
  for (size_t i = 0; i < t.size();) {
    const size_t n = CharLen(t, i);
    const ImVec2 c = f->CalcTextSizeA(px, FLT_MAX, 0, t.c_str() + i, t.c_str() + i + n);
    i += n;
    w += c.x + (i < t.size() ? px * gap : 0), h = std::max(h, c.y);
  }
  return ImVec2(w, h);
}
void Spaced(ImDrawList* d, ImFont* f, float px, ImVec2 at, ImU32 colour, const std::string& t, float gap, bool centre, float shadow) {
  const ImVec2 size = SpacedSize(f, px, t, gap);
  float x = centre ? at.x - size.x * 0.5f : at.x;
  const float y = at.y - size.y * 0.5f;
  for (size_t i = 0; i < t.size();) {
    const size_t n = CharLen(t, i);
    const char *a = t.c_str() + i, *z = a + n;
    if (shadow > 0) d->AddText(f, px, ImVec2(x + shadow, y + shadow), IM_COL32(0, 0, 0, 255), a, z);
    d->AddText(f, px, ImVec2(x, y), colour, a, z);
    x += f->CalcTextSizeA(px, FLT_MAX, 0, a, z).x + px * gap;
    i += n;
  }
}

class ModsPanel final : public rex::ui::ImGuiDialog {
 public:
  explicit ModsPanel(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    // (one log line each time the hint or the stop is first drawn: a run answers without pictures, which can't hold
    // the overlay)
    static int drawn = 0;  // (0 nothing, 1 the hint, 2 the stop)
    static int shown_for = 0;  // (frames the wheel has been up on CREATED SUPERSTAR)
    const auto said = [&](int what, const char* text) {
      if (drawn != what) REXLOG_INFO("[svr2011] rtwm streak: {} drawn ({:.0f} x {:.0f})", text, io.DisplaySize.x, io.DisplaySize.y);
      drawn = what;
    };
    if (!PanelShows()) return void((drawn = 0, shown_for = 0));
    // (the screen's places in 1280 x 720, as the game's pictures show them; the menus are drawn to the height and
    // centred, so a wider screen moves them to the middle)
    const float w = io.DisplaySize.x, h = io.DisplaySize.y, u = h / 720.0f;
    const auto P = [&](float x, float y) { return ImVec2(w * 0.5f + (x - 640) * u, h * 0.5f + (y - 360) * u); };
    ImDrawList* d = ImGui::GetForegroundDrawList();
    const ImU32 gold = IM_COL32(236, 186, 64, 255), dark = IM_COL32(16, 14, 12, 255), shade = IM_COL32(34, 28, 22, 255);
    ImFont* f = svr2011::MatchHudFont();  // (the menu pages' font, not ImGui's own)
    const ImU32 label_gold = IM_COL32(240, 198, 88, 255);  // (the game's label letters, from its pictures)
    if (g_panel_sel.load() != 1) {
      // On CREATED SUPERSTAR the picture under it is a superstar of the wheel: a small "MODS" and an arrow down just
      // under the panel, right of the game's own arrow, says MODS is there (Main, 30 Dec: ease of use). A tap goes there.
      if (WheelRow() != 0) return void((drawn = 0, shown_for = 0));
      // (not in the wheel's first half second: the step turns 1 as A is pressed, while the story's page is still turning into the wheel -
      // T1 m40e's picture had the hint over the Undertaker's card)
      if (++shown_for < 30) return;
      said(1, "the MODS hint under CREATED SUPERSTAR");
      const ImVec2 a = P(298, 397), z = P(386, 423);
      d->AddRectFilled(a, z, IM_COL32(10, 8, 6, 225), 5 * u);
      d->AddRect(a, z, gold, 5 * u, 0, 1.5f * u);
      const float hp = 17 * u;
      Spaced(d, f, hp, ImVec2(a.x + 8 * u, (a.y + z.y) * 0.5f), label_gold, "MODS", 0.12f, false, 0);
      const float ax = z.x - 16 * u, ay = (a.y + z.y) * 0.5f;
      d->AddTriangleFilled(ImVec2(ax - 7 * u, ay - 4 * u), ImVec2(ax + 7 * u, ay - 4 * u), ImVec2(ax, ay + 5 * u), gold);
      svr2011::HudShot("rtwm mods hint");  // (test pictures with the overlay: SVR2011_TEST_HUD_SHOT - match_hud.h)
      if (ImGui::IsMouseClicked(0)) {
        const ImVec2 m = io.MousePos;
        if (m.x >= a.x && m.x <= z.x && m.y >= a.y && m.y <= z.y) g_panel_sel = 1;
      }
      return;
    }
    said(2, "the MODS stop");
    // The middle panel (CREATED SUPERSTAR's picture: 175,198 - 385,392), ours over it: our icon, a figure in a cog.
    d->AddRectFilledMultiColor(P(177, 200), P(383, 390), shade, shade, dark, dark);
    d->AddRect(P(175, 198), P(385, 392), gold, 0, 0, 3 * u);
    const ImVec2 c = P(280, 266);
    for (int k = 0; k < 10; ++k) {
      const float t = float(k) * 3.14159265f / 5;
      d->AddCircleFilled(ImVec2(c.x + std::cos(t) * 48 * u, c.y + std::sin(t) * 48 * u), 9 * u, gold);
    }
    d->AddCircleFilled(c, 44 * u, gold);
    d->AddCircleFilled(c, 35 * u, dark);
    d->AddCircleFilled(ImVec2(c.x, c.y - 13 * u), 9 * u, gold);
    d->AddRectFilled(ImVec2(c.x - 15 * u, c.y), ImVec2(c.x + 15 * u, c.y + 21 * u), gold, 7 * u);
    // The gold label across it (CREATED SUPERSTAR's: 310,343 - 660,387, slanted ends, chevrons out), MODS on it.
    const ImVec2 q[4] = {P(322, 345), P(650, 345), P(638, 385), P(310, 385)};
    d->AddQuadFilled(q[0], q[1], q[2], q[3], IM_COL32(10, 8, 6, 255));  // (opaque: the game's CREATED SUPERSTAR under it showed through, T1 m40e)
    d->AddQuad(q[0], q[1], q[2], q[3], gold, 2.5f * u);
    d->AddTriangleFilled(P(312, 351), P(330, 365), P(312, 379), IM_COL32(200, 40, 30, 255));
    d->AddTriangleFilled(P(648, 351), P(630, 365), P(648, 379), IM_COL32(200, 40, 30, 255));
    const float px = 30 * u;
    std::string label = "MODS";
    {
      std::lock_guard lock(g_panel_mutex);
      const size_t k = size_t(g_panel_pick.load());
      if (k < g_panel_names.size()) label = g_panel_names[k];
    }
    const ImVec2 mid = P(480, 365);
    // (a long name is set smaller, to stay inside the label's 300 px)
    float lpx = px;
    while (lpx > 14 * u && SpacedSize(f, lpx, label, 0.18f).x > 300 * u) lpx -= 1 * u;
    Spaced(d, f, lpx, mid, label_gold, label, 0.18f, true, 2 * u);
    if (g_panel_mods.load() > 1) {  // (small arrows: LEFT / RIGHT go through the mods)
      const float half = SpacedSize(f, lpx, label, 0.18f).x * 0.5f + 12 * u, ay = mid.y;
      d->AddTriangleFilled(ImVec2(mid.x - half, ay - 6 * u), ImVec2(mid.x - half, ay + 6 * u), ImVec2(mid.x - half - 8 * u, ay), label_gold);
      d->AddTriangleFilled(ImVec2(mid.x + half, ay - 6 * u), ImVec2(mid.x + half, ay + 6 * u), ImVec2(mid.x + half + 8 * u, ay), label_gold);
    }
    // (how many, small, under the label)
    const PanelWords& t = Words();
    const int n = g_panel_mods.load();
    (void)t;
    const std::string sub = n == 1 ? std::string("MODS") : fmt::format("MODS   {} / {}", g_panel_pick.load() + 1, n);
    const float spx = 16 * u;
    Spaced(d, f, spx, ImVec2(c.x, P(0, 330).y), IM_COL32(230, 225, 215, 255), sub, 0.08f, true, 1 * u);
    svr2011::HudShot("rtwm mods stop");
    if (ImGui::IsMouseClicked(0)) {  // (a click / tap on the panel or its label: A)
      const ImVec2 m = io.MousePos, a = P(175, 198), z = P(660, 392);
      if (m.x >= a.x && m.x <= z.x && m.y >= a.y && m.y <= z.y) g_panel_click = 2;
    }
  }
};
}  // namespace

namespace svr2011 {
void InstallRtwmModsPanel(rex::ui::ImGuiDrawer* drawer) { new ModsPanel(drawer); }  // (lives for the whole run)
}  // namespace svr2011
