// WWE SmackDown vs. Raw 2011 - backstage access online (online_access.h).
//
// Test aids: SVR2011_TEST_ACCESS_ONLINE=1 - offered before it is proven (on every PC). SVR2011_TEST_ACCESS_SKEW=1 - this game tells another answer than it has: the way stays shut in both, and the CHAT says so.
#include "online_access.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <mutex>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>

#include "online_access_core.h"
#include "online_chat.h"
#include "p2p.h"
#include "util.h"

#include "generated/default/svr2011_init.h"

namespace svr2011 {
namespace {

constexpr bool kProven = true;  // (OA1 to OA3 and OA1Y, a player's own Y at the gate, have passed)

std::mutex g_mutex;
access::Way g_way;           // (under g_mutex, as the next)
int64_t g_told_at = 0, g_first_at = 0;
bool g_said_shut = false;
std::array<uint32_t, 8> g_words{};
uint32_t g_places = 0;       // (who had a word at the last step)

uint64_t Me() {
  static const uint64_t x = std::strtoull(rex::cvar::Query<std::string>("online_xuid").c_str(), nullptr, 16);
  return x;
}
std::vector<uint64_t> Others(const P2PLobby& lobby) {
  std::vector<uint64_t> o;
  for (const uint64_t x : lobby.members)
    if (x != Me()) o.push_back(x);
  return o;
}

}  // namespace

bool OnlineAccessOffered() {
  static const bool on = kProven || EnvFlag("SVR2011_TEST_ACCESS_ONLINE");
  return on;
}

void OnlineAccessBegin(bool on) {
  if (!OnlineAccessOffered()) return;
  static uint32_t number = uint32_t(std::chrono::system_clock::now().time_since_epoch().count() / 1000);  // (a game started again counts on from elsewhere)
  std::lock_guard lock(g_mutex);
  if (!on && !g_way.load) return;
  if (!++number) ++number;
  g_way.Begin(on ? number : 0);
  g_told_at = g_first_at = 0, g_said_shut = false;
  if (on) REXLOG_INFO("online access: this match has it (load {:08X}) - the way opens when every game has the same", number);
}

void OnlineAccessTell(const std::string& answer) {
  const int64_t now = NowMs();
  std::vector<uint8_t> out;
  std::string shut;
  {
    std::lock_guard lock(g_mutex);
    if (!g_way.load) return;
    static const bool skew = EnvFlag("SVR2011_TEST_ACCESS_SKEW");
    const std::string text = answer.empty() || !skew ? answer : answer + " (test)";
    if (g_way.mine != text) {
      g_way.mine = text, g_told_at = 0;
      if (!text.empty()) {
        g_first_at = now;
        REXLOG_INFO("online access: this game is ready - {}", text);
      }
    }
    if (text.empty() || g_way.open || g_way.shut || now - g_told_at < 500) return;
    g_told_at = now;
    const P2PLobby lobby = P2PMatchLobby();
    if (!lobby.in) return;
    out = access::Write(kOnlineAccessMessage, lobby.session, Me(), g_way);
    for (const uint64_t x : Others(lobby)) {
      const auto it = g_way.theirs.find(x);
      const bool other = it != g_way.theirs.end() && it->second.heard == g_way.load && !it->second.text.empty() && it->second.text != g_way.mine;
      if (!g_said_shut && (other || now - g_first_at > 60000)) {
        g_said_shut = true;
        shut = other ? "The two games haven't loaded the same rooms: no way backstage in this match. Next time install the newest file of these rooms on both, and start both games again." : "The other game hasn't got its rooms ready yet: no way backstage so far.";
        REXLOG_WARN("online access: {} This game: {}; player {:016X}: {}", shut, g_way.mine, x, it == g_way.theirs.end() ? "nothing heard" : it->second.text);
      }
    }
  }
  P2PSendMods(out);
  if (!shut.empty()) OnlineChatShow("", shut);
}

void OnlineAccessGone() {
  if (!OnlineAccessOffered()) return;
  std::lock_guard lock(g_mutex);
  if (g_way.load && !g_way.mine.empty()) REXLOG_WARN("online access: this game's room has gone - the way shuts in every game");
  g_way.Gone();
}

bool OnlineAccessOpen() {
  std::lock_guard lock(g_mutex);
  return g_way.load && g_way.open;
}
bool OnlineAccessWord(uint32_t place, uint32_t* word) {
  std::lock_guard lock(g_mutex);
  if (place >= g_words.size() || !(g_places >> place & 1)) return false;
  *word = g_words[place];
  return true;
}

uint32_t OnlineAccessPut(uint32_t word) {
  if (!OnlineAccessOffered()) return word;
  std::lock_guard lock(g_mutex);
  if (!g_way.load || (!g_way.gone && (g_way.open || g_way.mine.empty()))) return word;
  return g_way.Put(word, g_way.Same(Others(P2PMatchLobby())));
}
uint32_t OnlineAccessTake(uint32_t place, uint32_t word) {
  if (!OnlineAccessOffered()) return word;
  std::lock_guard lock(g_mutex);
  return g_way.Take(place, word);
}
void OnlineAccessNoteWord(uint32_t place, uint32_t word) {
  if (!OnlineAccessOffered()) return;
  std::lock_guard lock(g_mutex);
  if (place < g_words.size()) g_words[place] = word;
}
void OnlineAccessStep(uint32_t places, uint32_t clock) {
  if (!OnlineAccessOffered()) return;
  std::lock_guard lock(g_mutex);
  g_places = places;
  const bool was = g_way.open, shut = g_way.shut;
  g_way.Step(places, clock);
  if (g_way.load && g_way.shut && !shut) REXLOG_INFO("online access: a game's room has gone - no way backstage from match frame {} on", clock);
  if (g_way.load && g_way.open && !was) REXLOG_INFO("online access: every game is ready - the way backstage is open from this step on");
}

void OnlineAccessMessage(const uint8_t* data, size_t size) {
  if (!OnlineAccessOffered()) return;
  uint64_t session = 0, from = 0;
  access::Answer a;
  if (!access::Read(data, size, Me(), &session, &from, &a) || from == Me()) return;
  const P2PLobby lobby = P2PMatchLobby();
  if (!lobby.in || session != lobby.session || std::find(lobby.members.begin(), lobby.members.end(), from) == lobby.members.end()) return;
  std::lock_guard lock(g_mutex);
  g_way.Heard(from, std::move(a));
}

}  // namespace svr2011

// This game's pad as a word (r3: where it goes, r4: the controller). Asked by the lockstep's send (sub_82893BD0), which puts it into its own
// entry and sends it: there the mark goes in. The other caller, for the pads a game reads at home, gets it as it is.
REX_EXTERN(__imp__sub_8221C510);
REX_HOOK_RAW(sub_8221C510) {
  constexpr uint32_t kSend = 0x82893CD4;
  const uint32_t out = ctx.r3.u32, lr = uint32_t(ctx.lr);
  __imp__sub_8221C510(ctx, base);
  if (lr != kSend || !out || !svr2011::OnlineAccessOffered()) return;
  uint8_t* p = base + out;
  const uint32_t word = uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3], now = svr2011::OnlineAccessPut(word);
  if (now != word) p[0] = uint8_t(now >> 24);
}
