// WWE SmackDown vs. Raw 2011 - MYSTERY OPPONENT (see mystery_opponent.h).
//
// A normal one on one (rule 0x00). The select screen still has its two
// panels (no match rule has a select layout of one pick), but the opponent's
// is never really chosen:
// - the player picks their superstar as usual; then the COM panel completes
//   by itself (B26: its cursor's A handler, sub_82463FD0 state 4, played
//   twice at once - pick and attire - whatever the COM cursor is on; the
//   cursor's per-frame update sub_82465038 starts it);
// - a "?" covers the COM panel's model and name (select screen) and the
//   opponent's model, name and the ticker (VS screen, then the loading screen);
// - when the people are built (sub_828BBEF0) person 1's slot gets the hidden
//   pick (CPU, team 1, the first attire);
// - the COM cursor's own pick can land in a later slot (a third wrestler):
//   slots 2-5 are emptied;
// - entrances are on for the match (live rules +38), the opponent enters
//   last (sub_828C3AC8's team order) and the controller is held from the
//   opponent's entrance start (their theme - another Play_MUS_ event - or
//   the first entrance's end) until 6 s into it: nothing skips the reveal,
//   the opponent's entrance itself can be skipped after it (report 2951f6),
//   and the player's own entrance before it can be skipped as ever (report
//   c00163: it was held too - 40 s of the player's own walk). Test aid
//   SVR2011_TEST_MYSTERY_HOLD_LOG=1 logs the hold's changes. The "?" goes when the entrances start (at the
//   latest: the match running, the entrances' end, the bell);
// - the opponent's slot is the CPU's as the select screen's CPU pick has it
//   (+4 1, the no-pad / CPU flag; slot -4's pad 6): with a second
//   controller in (mnk_mode's keyboard) the COM panel is player 2's. +4 0
//   made the opponent a player's - a pad played him, A never skipped his
//   entrance (report 2951f6). Test aids: SVR2011_TEST_MYSTERY_SLOT_LOG=1
//   logs slots 0-1's bytes -8..+7 as built (any match);
//   SVR2011_TEST_MYSTERY_NO_ORDER=1 leaves the game's entrance order.
//
// The pick: any selectable superstar (the roster records), the installed
// superstar mods, the managers with the M tile on; never the player's own
// pick (by id, name or same person), the player's gender unless
// mixed_gender_matches is on. Test aids: SVR2011_TEST_MYSTERY=<id> picks that
// id; SVR2011_TEST_SELECT_LOG=1 logs the select cursors' A presses;
// SVR2011_TEST_MYSTERY_NO_EVENT=1 ignores the entrances' sound events (the
// reveal's fallbacks).

#include "big_roster.h"
#include "mystery_opponent.h"

#include <algorithm>
#include <atomic>
#include <cfloat>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include <imgui.h>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/system/xmemory.h>
#include <rex/ui/imgui_dialog.h>

#include "generated/default/svr2011_init.h"
#include "king_of_the_ring.h"
#include "match_hud.h"
#include "random_pick.h"
#include "rtwm_streak.h"
#include "superstar_mods.h"
#include "../modmaker/svrfmt/bytes.h"

namespace {

constexpr uint32_t kRule = 0x00;  // ONE ON ONE -> NORMAL
constexpr uint32_t kLive = 0x82E3DE00;  // the live rules (+0: the rule)
constexpr uint32_t kSlots = 432, kSlotSize = 2116;
constexpr uint32_t kSelect = 0x82EDE630;  // the select manager: +13520 page, panels +120 + page * 1352 + i * 204
constexpr uint32_t kIdToIndex = 0x82DB3610, kRecords = 0x82E407C0, kRecordSize = 260;
constexpr uint32_t kOwnId = 32, kName = 34, kGender = 208, kSelectable = 221, kSamePerson = 228, kDlc = 257;
constexpr uint32_t kManagers[] = {147, 186, 251, 296, 274};  // (managers.cpp)
// The select cursor (sub_82463FD0's object is cursor + 44): its state, the
// player it picks for.
constexpr uint32_t kCursorState = 4904, kCursorPlayer = 240;
constexpr uint32_t kStatePick = 4, kStateAttire = 6;

using Clock = std::chrono::steady_clock;

using svrfmt::Rd32, svrfmt::Rd16, svrfmt::Wr32, svrfmt::Wr16;

uint8_t* g_base = nullptr;
std::atomic<bool> g_on{false};
std::atomic<svr2011::MysteryGiven> g_given{nullptr};  // (KING OF THE RING: who the opponent is)
uint32_t g_pick = 0;                     // the opponent (0: not chosen yet)
std::atomic<uint32_t> g_replaced{0};     // the COM panel's pick the hidden one replaced (its id)
std::atomic<int64_t> g_select_seen{0};  // the select screen's last frame (ms)
std::atomic<bool> g_player_ready{false};  // the player's panel is decided
std::atomic<bool> g_vs{false};           // the COM panel done: the VS screen (under it the select's panels still draw)
std::atomic<bool> g_loading{false};      // the people built: the loading screen, until the entrances
std::atomic<int64_t> g_vs_since{0};      // (ms) the COM panel's pick
std::atomic<int64_t> g_entrances_since{0};  // (ms) the entrances started (0: not now) - until the bell
constexpr uint32_t kNobody = 1000;            // (0 is one: the Created Superstar in save slot 0)
std::atomic<uint32_t> g_player_id{kNobody};  // the player's pick (the VS screen's name)
std::atomic<bool> g_auto_done{false};
std::atomic<bool> g_online{false};         // an online MYSTERY OPPONENT match (MysteryOpponentOnline)      // the COM panel completed for the player (B26)
std::atomic<int64_t> g_hold_until{0};     // (ms) the entrances' input hold ends then (0: not set - the 4-minute cap)
std::string g_first_theme;                // the first entrance's sound event (the sound thread only)
constexpr int64_t kHoldAfterReveal = 6000;  // (ms) the opponent seen walking out before their entrance can be skipped

int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
}

// The opponent's entrance is under way: the controller held (no skipping) until a few seconds on - once.
void ReleaseHoldSoon(const char* why) {
  int64_t none = 0;
  if (g_hold_until.compare_exchange_strong(none, NowMs() + kHoldAfterReveal))
    REXLOG_INFO("mystery opponent: {} - the opponent's entrance can be skipped in {} s", why, kHoldAfterReveal / 1000);
}

const uint8_t* Record(uint8_t* base, uint32_t id) {
  if (id == 0 || id >= 1000) return nullptr;
  const uint32_t index = svr2011::RosterIndex(base, id);
  if (index >= 1000) return nullptr;
  const uint8_t* rec = base + svr2011::RosterEntry(kRecords, kRecordSize, index);
  return Rd16(rec + kOwnId) == id ? rec : nullptr;
}

std::string Name(const uint8_t* rec) {
  return rec ? std::string(reinterpret_cast<const char*>(rec + kName), strnlen(reinterpret_cast<const char*>(rec + kName), 32))
             : std::string();
}

// The same superstar as `player` (the id, the name, the same person).
bool SamePerson(uint8_t* base, uint32_t id, uint32_t player) {
  const uint8_t* a = Record(base, id);
  const uint8_t* b = Record(base, player);
  if (id == player) return true;
  if (!a || !b) return false;
  return Name(a) == Name(b) || (Rd16(a + kSamePerson) && Rd16(a + kSamePerson) == Rd16(b + kSamePerson)) ||
         Rd16(a + kSamePerson) == player || Rd16(b + kSamePerson) == id;
}

// 0 a man, 1 a woman, -1 unknown. A Created Superstar (ids 0-49) has no roster record: theirs is in the save, as
// sub_8257AF18 finds it.
int Gender(uint8_t* base, uint32_t id) {
  if (id < 50) {
    const uint32_t save = Rd32(base + 0x82E407B4);
    return save ? base[save + 0x13F9C + id * 1724 + kGender] : -1;
  }
  const uint8_t* rec = Record(base, id);
  return rec ? rec[kGender] : -1;
}

uint32_t Choose(uint8_t* base, uint32_t player, const std::vector<uint32_t>& taken = {}) {
  if (const char* v = taken.empty() ? std::getenv("SVR2011_TEST_MYSTERY") : nullptr) {
    const uint32_t id = uint32_t(std::atoi(v));
    if (Record(base, id)) return id;
  }
  const int me = Gender(base, player);
  const bool any_gender = rex::cvar::GetFlagByName("mixed_gender_matches") != "false";
  auto fits = [&](uint32_t id) {
    const uint8_t* rec = Record(base, id);
    return rec && !SamePerson(base, id, player) && (any_gender || me < 0 || rec[kGender] == me) &&
           std::none_of(taken.begin(), taken.end(), [&](uint32_t t) { return SamePerson(base, id, t); });
  };
  std::vector<uint32_t> pool;
  for (uint32_t id = 1; id < 1000; ++id) {
    const uint8_t* rec = Record(base, id);
    if (rec && rec[kSelectable] == 1 && !rec[kDlc] && fits(id)) pool.push_back(id);
  }
  for (uint32_t id : svr2011::SuperstarModIds(false))
    if (fits(id) && std::find(pool.begin(), pool.end(), id) == pool.end()) pool.push_back(id);
  if (rex::cvar::GetFlagByName("managers_tile") != "false")
    for (uint32_t id : kManagers)
      if (fits(id) && std::find(pool.begin(), pool.end(), id) == pool.end()) pool.push_back(id);
  if (pool.empty()) return 0;
  static std::mt19937 rng{std::random_device{}()};
  return pool[rng() % pool.size()];
}

// The "?": over the COM panel on the select screen; over the opponent's
// model, name and the ticker on the VS screen and the loading screen after it.
class Hidden final : public rex::ui::ImGuiDialog {
 public:
  explicit Hidden(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    if (!g_on.load() || !g_base) return;
    // (the VS layout from the COM panel's pick to the entrances - the VS and
    // loading screens; the select layout while its panels draw)
    const bool vs = g_vs.load() || g_loading.load();
    const bool select = !vs && NowMs() - g_select_seen.load() < 300;
    static int64_t vs_since = 0;  // (test pictures: the cover once the VS screen itself is up)
    if (!vs) vs_since = 0;
    else if (!vs_since) vs_since = NowMs();
    if (!select && !vs) return;
    const float w = io.DisplaySize.x, h = io.DisplaySize.y;
    const bool king = g_given.load() != nullptr;
    if (king && g_loading.load()) {
      svr2011::DrawKingOfTheRing(w, h);
      return;
    }
    // (KING OF THE RING: the opponent's name in the "?"s' places, once it is known)
    std::string who = king ? svr2011::KingOfTheRingOpponentName() : std::string();
    const bool named = !who.empty();
    if (!named) who = "?";
    const float gw = std::min(w, h * 16.0f / 9.0f), gh = gw * 9.0f / 16.0f;
    const float s = gh / 720.0f, ox = (w - gw) * 0.5f, oy = (h - gh) * 0.5f;
    auto P = [&](float fx, float fy) { return ImVec2(ox + fx * gw, oy + fy * gh); };
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImFont* font = king ? svr2011::MatchHudFont() : ImGui::GetFont();
    const ImU32 kDark = IM_COL32(8, 8, 12, 250), kRed = IM_COL32(200, 30, 32, 255), kWhite = IM_COL32(255, 255, 255, 255);
    auto centred = [&](float size, ImVec2 a, ImVec2 b, const char* text, ImU32 colour) {
      ImVec2 z = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
      if (const float room = (b.x - a.x) * 0.94f; named && z.x > room)
        size *= room / z.x, z = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
      dl->AddText(font, size, ImVec2((a.x + b.x - z.x) * 0.5f, (a.y + b.y - z.y) * 0.5f), colour, text);
    };
    auto question = [&](ImVec2 a, ImVec2 b) {
      dl->AddRectFilledMultiColor(a, b, kDark, IM_COL32(28, 6, 8, 250), IM_COL32(28, 6, 8, 250), kDark);
      const float qs = std::min(b.y - a.y, b.x - a.x) * 0.9f;
      centred(qs, ImVec2(a.x + 5 * s, a.y + 5 * s), ImVec2(b.x + 5 * s, b.y + 5 * s), who.c_str(), IM_COL32(0, 0, 0, 200));
      centred(qs, a, b, who.c_str(), kRed);
    };
    if (select) {
      // The COM panel (picked by itself: B26): a "?" over its model and its
      // name - only those, in the panel's own look (no plate of ours).
      question(P(0.60f, 0.03f), P(0.86f, 0.315f));
      const ImVec2 a = P(0.522f, 0.318f), b = P(0.852f, 0.372f);
      dl->AddRectFilled(a, b, IM_COL32(12, 12, 16, 255), 3 * s);
      centred(32 * s, a, b, who.c_str(), kWhite);
    } else {
      // The VS screen: the opponent's model, their half of the names, the ticker.
      question(P(0.50f, 0.08f), P(0.82f, 0.515f));
      const ImVec2 a = P(0.50f, 0.555f), b = P(0.84f, 0.70f);  // (down over the names line: "VS. <name>" showed under it)
      dl->AddRectFilled(a, b, IM_COL32(0, 0, 0, 255));
      const std::string them = named ? who : king ? "KING OF THE RING" : "MYSTERY OPPONENT";
      centred(44 * s, a, b, them.c_str(), kWhite);
      dl->AddRectFilled(P(0.135f, 0.79f), P(0.80f, 0.858f), IM_COL32(24, 24, 28, 255));
      const std::string me = Name(Record(g_base, g_player_id.load()));
      const std::string event = king ? "KING OF THE RING - " : "MAIN EVENT - ";
      const std::string ticker = event + (me.empty() ? "" : me + " vs. ") + them;
      centred(24 * s, P(0.135f, 0.79f), P(0.80f, 0.858f), ticker.c_str(), IM_COL32(255, 200, 60, 255));
    }
    // (test pictures of the VS screen: 3, 4 and 5 s after the pick, so that one surely lies on the screen itself)
    const int64_t up = vs ? NowMs() - vs_since : 0;
    const char* at = up > 5000 ? "opponent, versus, third: " : up > 4000 ? "opponent, versus, second: " : up > 3000 ? "opponent, versus, first: " : "opponent, versus: ";
    svr2011::HudShot(std::string(select ? "opponent, select: " : at) + who);
  }
};

}  // namespace

namespace svr2011 {

uint32_t MysteryOpponentString(uint32_t id, rex::memory::Memory* memory) {
  static const char* const kText[] = {
      "MYSTERY OPPONENT",
      "Pick your Superstar - your opponent is a surprise, revealed only when they make their entrance."};
  static uint32_t text[2] = {};
  if ((id != kMysteryLabel && id != kMysteryText) || !memory) return 0;
  const uint32_t k = id - kMysteryLabel;
  if (!text[k]) {
    const uint32_t n = uint32_t(std::strlen(kText[k]) + 1);
    text[k] = memory->SystemHeapAlloc(n);
    if (text[k]) std::memcpy(memory->TranslateVirtual<char*>(text[k]), kText[k], n);
  }
  return text[k];
}

uint32_t RandomSuperstar(uint8_t* base, uint32_t player, const std::vector<uint32_t>& taken) {
  return Choose(base, player, taken.empty() ? std::vector<uint32_t>{player} : taken);
}
std::string SuperstarName(uint8_t* base, uint32_t id) { return Name(Record(base, id)); }
bool SameSuperstar(uint8_t* base, uint32_t a, uint32_t b) { return SamePerson(base, a, b); }

void MysteryOpponentSetup(uint8_t* base, bool on, MysteryGiven given) {
  g_base = base;
  g_given = on ? given : nullptr;
  g_on = on;
  g_pick = 0;
  if (g_replaced.exchange(0)) REXLOG_INFO("mystery opponent: the replaced pick's title fix-up cleared (a new set-up)");
  g_vs = false;
  g_loading = false;
  g_entrances_since = 0;
  g_hold_until = 0;
  g_player_ready = false;
  g_player_id = kNobody;
  g_auto_done = false;
  if (on) REXLOG_INFO("mystery opponent: on{}", given ? " (given)" : "");
}

bool MysteryOpponentMatch() { return g_on.load(); }

uint32_t MysteryOpponentHolder(uint32_t id) {
  // (once, for the mystery match just played: g_replaced is cleared here, at the next set-up and when a later match's
  // people are built - a later title match won by that superstar keeps his title)
  const uint32_t was = g_replaced.load();
  if (!g_pick || !was || (id & 0xFFFF) != was) return id;
  g_replaced = 0;
  REXLOG_INFO("mystery opponent: the title's new holder {} (the COM panel's pick) -> {} (the opponent); cleared", was, g_pick);
  return g_pick;
}

void MysteryOpponentMatchOver() {
  if (g_on.exchange(false)) REXLOG_INFO("mystery opponent: off - the match is over");
  g_entrances_since = 0;
  g_hold_until = 0;
  g_vs = false;
  g_loading = false;
}

void MysteryOpponentOnline(bool on) {
  if (g_online.exchange(on) != on && on) REXLOG_INFO("mystery opponent: online - the lobby's CPU enters last");
}

void MysteryOpponentFill(PPCContext& ctx, uint8_t* base, uint32_t match) {
  // (test aid SVR2011_TEST_MYSTERY_SLOT_LOG=1: slots 0 and 1's bytes -8..+7 as built, any match)
  if (static const bool slot_log = std::getenv("SVR2011_TEST_MYSTERY_SLOT_LOG") != nullptr; slot_log && match)
    for (uint32_t i = 0; i < 2; ++i) {
      std::string b;
      for (int k = -8; k < 8; ++k) b += fmt::format(" {:02X}", base[match + kSlots + i * kSlotSize + k]);
      REXLOG_INFO("mystery opponent: slot {} (mystery {}):{}", i, g_on.load(), b);
    }
  if (!g_on.load() || !match || base[kLive] != kRule) {
    // (a later match's people: the replaced pick's title fix-up is over)
    if (match && g_replaced.exchange(0)) REXLOG_INFO("mystery opponent: the replaced pick's title fix-up cleared (another match)");
    return;
  }
  uint8_t* me = base + match + kSlots;
  uint8_t* slot = base + match + kSlots + kSlotSize;
  const uint32_t player = Rd32(me + 8) / 100;
  const MysteryGiven given = g_given.load();
  if (given || !g_pick || SamePerson(base, g_pick, player)) {
    const uint32_t named = given ? given(base, player) : 0;
    g_pick = named ? named : Choose(base, player);
    if (!g_pick) {
      REXLOG_WARN("mystery opponent: nobody to choose from");
      return;
    }
    REXLOG_INFO("mystery opponent: {} (id {})", Name(Record(base, g_pick)), g_pick);
  }
  // (the COM panel's pick, whoever it was, becomes the hidden one)
  if (const uint32_t was = Rd32(slot + 8) / 100; was != g_pick && was < 1000) g_replaced = was;
  Wr32(slot + 8, g_pick * 100 + 2);  // (attire: the first, as the select screen gives)
  Wr16(slot + 54, uint16_t(g_pick));
  // (the slot's title - +37, the one the opponent holds, from the save's title holders as sub_825EA208 asks: as
  // test_match.cpp's people. Report c00163: the slot kept the COM panel's pick's title - in a title match the hidden
  // one walked out as that pick's champion and the title never changed hands)
  {
    const auto held = [&](uint32_t kind) {
      PPCContext c = ctx;
      c.r3.u64 = g_pick, c.r4.u64 = kind;
      sub_828BDEF8(c, base);
      return c.r3.u32 & 0xFF;
    };
    uint32_t title = held(1);
    if (title == 255) title = held(2);
    if (slot[37] != title)
      REXLOG_INFO("mystery opponent: the slot's title {} -> {} (the opponent's own)", slot[37], title);
    slot[37] = uint8_t(title);
    if (title == 255) slot[39] = 255, slot[38] &= uint8_t(~1);
  }
  slot[5] = 1;   // (team)
  slot[4] = 1;   // (the no-pad / CPU flag, as the select screen's CPU pick has it - report 2951f6: 0 here made the
                 // opponent a player's: a pad played him and only "his" player could skip his entrance)
  slot[-8] = 1;  // (controller: the CPU)
  // (and slot -4's low bits 6 - the character's +1152, the pad that plays him: the select screen's CPU picks have
  // 6. Report 2951f6: with a second controller in - mnk_mode's keyboard is player 2 - the COM panel is player 2's
  // and kept its pad 1: the opponent was played by an idle keyboard, not the AI)
  if ((slot[-4] & 7) != 6) {
    REXLOG_INFO("mystery opponent: the opponent's pad {} -> the CPU", slot[-4] & 7);
    slot[-4] = uint8_t((slot[-4] & ~7) | 6);
  }
  // (the COM cursor's own pick can land in a slot after it - a third
  // wrestler: the match is a one on one, every later slot empty)
  for (uint32_t i = 2; i < 6; ++i) {
    uint8_t* other = base + match + kSlots + i * kSlotSize;
    if (Rd32(other + 8) != 51200) {
      REXLOG_INFO("mystery opponent: slot {} emptied ({})", i, Name(Record(base, Rd32(other + 8) / 100)));
      Wr32(other + 8, 51200);
    }
  }
  if (g_vs.load()) g_loading = true;
}

void MysteryOpponentEvent(const char* e) {
  if (!g_on.load()) return;
  if (!std::strncmp(e, "Play_Bgn_match_bell", 19)) {
    MysteryOpponentReveal("the bell");
    if (g_entrances_since.exchange(0)) REXLOG_INFO("mystery opponent: the bell - the controller back");
    return;
  }
  static const bool no_event = std::getenv("SVR2011_TEST_MYSTERY_NO_EVENT") != nullptr;  // (tests: the fallbacks)
  if (no_event) return;
  // (the opponent's entrance - they enter last: another entrance theme after the first one's. Report 2951f6: the
  // controller was held through a 3-minute opponent's entrance too - only the reveal is held, not the entrance)
  if (g_entrances_since.load() && !g_loading.load() && !g_vs.load()) {
    if (!std::strncmp(e, "Play_MUS_", 9) && g_first_theme != e) ReleaseHoldSoon("the opponent's theme");
    return;
  }
  if (!g_loading.load() && !g_vs.load()) return;
  if (std::strncmp(e, "Play_MUS_", 9) != 0 && std::strncmp(e, "Play_Ent_", 9) != 0) return;
  g_vs = false;
  g_loading = false;
  g_first_theme = e;
  g_hold_until = 0;
  g_entrances_since = NowMs();
  REXLOG_INFO("mystery opponent: the entrances start ({:.40}) - revealed; the player's own entrance can be skipped, the "
              "opponent's not for its first {} s", e, kHoldAfterReveal / 1000);
}

void MysteryOpponentReveal(const char* why) {
  if (!g_on.load()) return;
  const bool vs = g_vs.exchange(false), loading = g_loading.exchange(false);
  if (vs || loading) REXLOG_INFO("mystery opponent: revealed ({}) - the \"?\" goes", why);
  // (the entrances' end or the match running - in report 2951f6's log the first entrance's end, just as the
  // opponent's started: the controller back a few seconds later)
  if (g_entrances_since.load()) ReleaseHoldSoon(why);
}

bool MysteryOpponentHoldsInput() {
  const int64_t since = g_entrances_since.load(), until = g_hold_until.load(), now = NowMs();
  // (held only from the opponent's entrance start - ReleaseHoldSoon - for its first seconds: the player's own
  // entrance before it skips as ever, report c00163)
  const bool held = since && g_on.load() && !g_given.load() && until && now < until;
  if (static const bool log = std::getenv("SVR2011_TEST_MYSTERY_HOLD_LOG") != nullptr; log) {
    static bool was = false;
    if (held != was) REXLOG_INFO("mystery opponent: input {}", held ? "held (the reveal)" : "free");
    was = held;
  }
  return held;
}

void MysteryOpponentLive(uint8_t* base, uint32_t live) {
  if (!g_on.load() || g_given.load() || !live) return;
  // (entrances on: the reveal. A standard-ring one on one with entrances on
  // already has 1 here as built, so this changes nothing then)
  base[live + 38] = 1;
}

void MysterySelectFrame(uint8_t* base) {
  if (!g_on.load()) return;
  g_select_seen = NowMs();
  // (the panels drawn again well after the COM pick: back from the VS screen)
  if (g_vs.load() && !g_loading.load() && NowMs() - g_vs_since.load() > 1500) {
    g_vs = false;
    REXLOG_INFO("mystery opponent: back on the select screen");
  }
  const uint32_t mgr = Rd32(base + kSelect);
  if (!mgr) return;
  const uint32_t page = Rd32(base + mgr + 13520);
  if (page > 8) return;
  const uint8_t* panel = base + mgr + 120 + page * 1352;  // (the player's)
  g_player_ready = Rd32(panel + 0xB8) == 1;
  g_player_id = Rd32(panel);
}

void InstallMysteryOpponentOverlay(rex::ui::ImGuiDrawer* drawer) { new Hidden(drawer); }

}  // namespace svr2011

// The character select cursor's A button: sub_82463FD0(cursor + 44), by the
// cursor's state (4: on the grid - picks the character under it and goes to
// 6, the attire; 6: confirms). For a MYSTERY OPPONENT match the COM panel's
// cursor (player 1) does both at once on its first A: the pick is never
// seen or used (sub_828BBEF0 puts the hidden one in its place).
REX_EXTERN(__imp__sub_82463FD0);
REX_HOOK_RAW(sub_82463FD0) {
  const uint32_t self = ctx.r3.u32;
  if (g_on.load()) {
    const uint32_t state = Rd32(base + self + kCursorState), player = Rd32(base + self + kCursorPlayer);
    static const bool log = std::getenv("SVR2011_TEST_SELECT_LOG") != nullptr;
    if (log) REXLOG_INFO("mystery opponent: select cursor {:08X} state {} player {}", self - 44, state, player);
    if (player == 1 && state == kStatePick) {
      g_vs = false;
      const auto saved = ctx;
      __imp__sub_82463FD0(ctx, base);
      if (Rd32(base + self + kCursorState) == kStateAttire) {
        ctx = saved;
        __imp__sub_82463FD0(ctx, base);
      }
      g_vs = true;
      g_vs_since = NowMs();
      REXLOG_INFO("mystery opponent: the COM panel done (cursor state {})", Rd32(base + self + kCursorState));
      if (const auto given = g_given.load(); given && g_player_id.load() != kNobody) given(base, g_player_id.load());
      return;
    }
  }
  __imp__sub_82463FD0(ctx, base);
}

// Entrance order: sub_828C3AC8(order, ...) turns the match's teams into
// entrance units in the order order[team] gives (int32 x 6; the lowest
// enters first - an identity order for an exhibition). For a MYSTERY
// OPPONENT match the opponent's team comes last: the reveal ends the
// entrances.
REX_EXTERN(__imp__sub_828C3AC8);
REX_HOOK_RAW(sub_828C3AC8) {
  // (online: the hidden one is the match's CPU - its match slot's controller,
  // [-8], is 1; the others are the players)
  int hidden = 1;
  if (g_online.load())
    if (const uint32_t match = Rd32(base + 0x82EDEB48)) {
      hidden = -1;
      for (int i = 0; i < 6; ++i)
        if (base[match + kSlots + uint32_t(i) * kSlotSize - 8] == 1) hidden = i;
    }
  static const bool no_order = std::getenv("SVR2011_TEST_MYSTERY_NO_ORDER") != nullptr;  // (tests: the game's order)
  if (!no_order && ((g_on.load() && !g_given.load() && base[kLive] == kRule) || (g_online.load() && hidden >= 0)) && ctx.r3.u32) {
    const uint32_t order = ctx.r3.u32, people = Rd32(base + 0x82E3DDFC);
    if (people) {
      // (the last-entering team: the one with the highest order - swapped with the hidden one's)
      int last = 0;
      for (int k = 0; k < 6; ++k)
        if (int32_t(Rd32(base + order + uint32_t(k) * 4)) > int32_t(Rd32(base + order + uint32_t(last) * 4))) last = k;
      const int8_t me = g_online.load() ? int8_t(last) : int8_t(base[people + 132 + 0 * 52 + 13]),
                   them = int8_t(base[people + 132 + uint32_t(hidden) * 52 + 13]);
      if (me >= 0 && me < 6 && them >= 0 && them < 6 && me != them) {
        const int32_t a = int32_t(Rd32(base + order + me * 4)), b = int32_t(Rd32(base + order + them * 4));
        if (a >= 0 && b >= 0 && b < a) {
          Wr32(base + order + me * 4, uint32_t(b));
          Wr32(base + order + them * 4, uint32_t(a));
          REXLOG_INFO("mystery opponent: the opponent enters last");
        }
      }
    }
  }
  __imp__sub_828C3AC8(ctx, base);
}

// The select cursor's per-frame update: sub_82465038(cursor) (its state at
// +4948, its player at +284, a list or roulette open at +28916, the screen at
// +272 - its fade at +92, 255 when the screen takes input). For a MYSTERY
// OPPONENT match the COM panel is completed by itself once the player's own
// pick is decided (B26: the opponent can't be chosen): its A handler is run
// as if A was pressed (above: pick and attire at once) - whatever superstar
// the cursor rests on, the hidden pick takes its place (sub_828BBEF0).
// Backing out of the COM panel (the player's panel open again) arms it again.
REX_EXTERN(__imp__sub_82465038);
REX_HOOK_RAW(sub_82465038) {
  const uint32_t cursor = ctx.r3.u32;
  const bool mod_shown = svr2011::RtwmShowModBegin(base);  // (RTWM's Streak list: its panel shows the mod)
  __imp__sub_82465038(ctx, base);
  svr2011::RtwmShowModEnd(base, mod_shown);
  if (cursor && !(g_on.load() && Rd32(base + cursor + 284) == 1)) svr2011::RandomPickFrame(ctx, base, cursor);  // (random_pick.h)
  if (!g_on.load() || !cursor) return;
  if (!g_player_ready.load()) {
    g_auto_done = false;
    return;
  }
  if (g_auto_done.load() || Rd32(base + cursor + 284) != 1 || Rd32(base + cursor + 4948) != kStatePick ||
      Rd32(base + cursor + 28916) != 0)
    return;
  const uint32_t screen = Rd32(base + cursor + 272);
  if (!screen) return;
  const uint32_t fade_bits = Rd32(base + screen + 92);
  float fade;
  std::memcpy(&fade, &fade_bits, 4);
  if (!(fade >= 255.0f)) return;  // (the screen not taking input yet: next frame)
  g_auto_done = true;
  REXLOG_INFO("mystery opponent: the COM panel completed for the player");
  const auto saved = ctx;
  ctx.r3.u64 = cursor + 44;
  sub_82463FD0(ctx, base);  // (the hooked A handler: pick and attire)
  ctx = saved;
}
