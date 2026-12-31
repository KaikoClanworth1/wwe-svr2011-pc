// WWE SmackDown vs. Raw 2011 - THEME ON ENTRY and CROWD BUILDS UP (see match_sounds.h).
//
// A theme of the game's own is played as its music manager plays an entrance's (the sound manager *0x82EC4D64, +0x54;
// vtable 0x82035F08): sub_825F1718(manager, message) - 0x58 bytes, +0 0 a theme by number, +4 the number - names the
// stream on its player (+0x1C0, vtable 0x82047BF0), sub_8261F040(player) starts it and sub_8261F838(player) stops it.
// A USER PLAYLIST theme (254: a mod's) is a song file: a host sound of ours.
#include "match_sounds.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <iterator>
#include <random>
#include <string>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/system/xmemory.h>

#include "generated/default/svr2011_init.h"
#include "big_roster.h"
#include "frame_rate.h"
#include "music.h"
#include "p2p.h"
#include "../modmaker/svrfmt/bytes.h"

REXCVAR_DEFINE_INT32(match_entry_theme, 0, "Audio",
                     "Whoever comes into a running match gets this many seconds of their theme (0: off; OPTIONS -> GAME)");
REXCVAR_DEFINE_BOOL(match_crowd, false, "Audio", "The crowd gets louder as a match goes on (OPTIONS -> GAME)");

namespace {

using svrfmt::Rd16, svrfmt::Rd32, svrfmt::Wr32;

constexpr uint32_t kChars = 0x82E3CC50, kFrames = 0x82E3CD0C, kMatchOver = 0x82E3DE00 + 288, kMatch = 0x82EDEB48;
constexpr uint32_t kSlots = 432, kSlotSize = 2116;
constexpr uint32_t kState = 446, kLost = 447, kTeam = 1800, kRole = 2624, kWaiting = 3;
constexpr uint32_t kProfiles = 0x82E7C920, kProfileSize = 1056, kEntrance = 0x1C0, kMusic = 0x10, kSongName = 0xCC;
constexpr uint32_t kUserPlaylist = 254, kNoMusic = 255;
constexpr uint32_t kSoundManager = 0x82EC4D64, kMusicManagerType = 0x82035F08, kMusicPlayerType = 0x82047BF0;
constexpr uint32_t kCrowd = 0xBC3;  // (the crowd's sound object)
constexpr const char* kCheers[] = {"Play_Sml_cheer_noises_9007_0_0", "Play_Cheer_wd_short_9010_0_0", "Play_Cheer_wd_long_9009_0_0",
                                   "Play_Loud_excited_9008_0_0", "Play_Cheer_wd_wild_9011_0_0"};
constexpr int kPeople = 6;
uint32_t g_names[std::size(kCheers)] = {};  // (guest strings)

// What the game's sounds told since the last update.
std::atomic<int> g_near_falls{0}, g_big_cheers{0}, g_themes{0};
thread_local bool t_ours = false;

template <class F>
void Call(PPCContext& ctx, uint8_t* base, F fn, uint32_t r3, uint32_t r4 = 0) {
  const PPCContext saved = ctx;
  // (a frame of its own: the callee may write a little above r1, and PlayTheme's message is there)
  ctx.r1.u64 = saved.r1.u32 - 512;
  ctx.r3.u64 = r3, ctx.r4.u64 = r4, ctx.r5.u64 = 0, ctx.r6.u64 = 0, ctx.r7.u64 = 0;
  fn(ctx, base);
  ctx = saved;
}

uint32_t MusicPlayer(const uint8_t* base, uint32_t* manager) {
  const uint32_t sound = Rd32(base + kSoundManager), m = sound ? Rd32(base + sound + 0x54) : 0;
  if (!m || Rd32(base + m) != kMusicManagerType) return 0;
  const uint32_t player = Rd32(base + m + 0x1C0);
  *manager = m;
  return player && Rd32(base + player) == kMusicPlayerType ? player : 0;
}

// The theme that plays now.
struct Theme {
  int host = -1;        // a song file
  bool game = false;    // the game's player
  uint32_t until = 0;   // the match's frame it ends at (0: none)
};
Theme g_theme;

void StopTheme(PPCContext& ctx, uint8_t* base) {
  if (!g_theme.until) return;
  uint32_t manager = 0;
  if (g_theme.host >= 0) svr2011::HostSoundStop(g_theme.host);
  if (g_theme.game)
    if (const uint32_t player = MusicPlayer(base, &manager)) Call(ctx, base, sub_8261F838, player);
  g_theme = {};
}

bool PlayTheme(PPCContext& ctx, uint8_t* base, uint32_t id, uint32_t until) {
  const uint32_t index = svr2011::RosterIndex(base, id);
  if (index >= svr2011::kMaxIndices) return false;
  const uint8_t* entrance = base + svr2011::RosterEntry(kProfiles, kProfileSize, index) + kEntrance;
  const uint32_t music = Rd16(entrance + kMusic);
  if (music == kNoMusic) return false;
  if (music == kUserPlaylist) {
    std::u16string name;
    for (uint32_t i = 0; i < 40; ++i)
      if (const uint16_t c = Rd16(entrance + kSongName + 2 * i)) name += char16_t(c);
      else break;
    const std::filesystem::path song = svr2011::GameUserSong(name);
    if (song.empty()) return false;
    const int h = svr2011::HostSoundStart(song, false, 0.8f);
    if (h < 0) return false;
    g_theme = {h, false, until};
  } else {
    uint32_t manager = 0;
    const uint32_t player = MusicPlayer(base, &manager);
    if (!player) return false;
    const uint32_t message = ctx.r1.u32 - 0x100;  // (between the caller's frame and Call's)
    std::memset(base + message, 0, 0x58);
    Wr32(base + message + 4, music);
    Call(ctx, base, sub_825F1718, manager, message);
    Call(ctx, base, sub_8261F040, player);
    g_theme = {-1, true, until};
  }
  REXLOG_INFO("[svr2011] theme on entry: superstar {} - music {}", id, music);
  return true;
}

void Entries(PPCContext& ctx, uint8_t* base, uint32_t frame, bool fresh, int seconds) {
  static bool in[kPeople] = {}, had[kPeople] = {}, waited[kPeople] = {};
  static uint32_t due[kPeople] = {};
  static int themes = 0;
  if (fresh) {
    for (int i = 0; i < kPeople; ++i) in[i] = had[i] = waited[i] = false, due[i] = 0;
    themes = g_themes.load();
  }
  const uint32_t match = Rd32(base + kMatch);
  for (int i = 0; i < kPeople; ++i) {
    const uint32_t c = Rd32(base + kChars + uint32_t(i) * 4);
    const bool now = c && !base[c + kState] && !base[c + kLost] && Rd32(base + c + kTeam) < 30;
    // (a gauntlet's waiting one, or nobody there before: not a partner tagged in)
    waited[i] = waited[i] || !c || (base[c + kState] == 1 && Rd32(base + c + kRole) == kWaiting);
    if (now && !in[i] && waited[i] && !had[i] && frame > 300) due[i] = frame + 30, themes = g_themes.load();
    if (now) had[i] = true, waited[i] = false;
    in[i] = now;
    if (!due[i] || frame < due[i]) continue;
    due[i] = 0;
    if (g_themes.load() != themes || !match) continue;  // (the game's own theme for them)
    const uint32_t id = Rd32(base + match + kSlots + uint32_t(i) * kSlotSize + 8) / 100;
    StopTheme(ctx, base);
    if (id && id < svr2011::kMaxIds) PlayTheme(ctx, base, id, frame + uint32_t(seconds) * 60);
  }
}

void Crowd(PPCContext& ctx, uint8_t* base, uint32_t frame, bool fresh) {
  static float excited = 0;
  static uint32_t next = 0, answer = 0, last = 0;
  static int near_falls = 0, big = 0;
  static std::mt19937 rng{std::random_device{}()};
  if (fresh) excited = 0.12f, next = frame + 600, answer = 0, last = frame, near_falls = g_near_falls, big = g_big_cheers;
  const float s = float(frame - last) / 60.0f;
  last = frame;
  // By itself from 0.12 to 0.6 in eight minutes; a near fall's lift goes again in about 20 s.
  excited = std::max(std::min(0.6f, 0.12f + float(frame) / 60.0f / 1000.0f), excited - s * 0.012f);
  if (const int n = g_near_falls.load(); n != near_falls) {
    near_falls = n;
    excited = std::min(1.0f, excited + 0.22f);
    answer = frame + 42;
  }
  if (const int n = g_big_cheers.load(); n != big) big = n, excited = std::min(1.0f, excited + 0.06f);
  int cheer = -1;
  const auto draw = [&] { return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng); };
  if (answer && frame >= answer) {
    answer = 0, cheer = excited > 0.5f ? 4 : 3;
  } else if (frame >= next) {
    cheer = excited < 0.25f ? 0 : excited < 0.4f ? 1 : excited < 0.6f ? 2 : excited < 0.8f || draw() < 0.5f ? 3 : 4;
    next = frame + uint32_t((22.0f - 16.0f * excited) * (0.8f + 0.4f * draw()) * 60.0f);
  }
  if (cheer < 0 || !g_names[cheer]) return;
  t_ours = true;
  Call(ctx, base, sub_82BEC030, g_names[cheer], kCrowd);
  t_ours = false;
}

}  // namespace

namespace svr2011 {

void InstallMatchSounds(rex::memory::Memory* memory) {
  for (size_t i = 0; i < std::size(kCheers); ++i) {
    const uint32_t n = uint32_t(std::strlen(kCheers[i]) + 1);
    if ((g_names[i] = memory->SystemHeapAlloc(n)) != 0) std::memcpy(memory->TranslateVirtual<char*>(g_names[i]), kCheers[i], n);
  }
}

void MatchSoundsEvent(const char* e) {
  if (t_ours || std::strncmp(e, "Play_", 5) != 0) return;
  if (std::strstr(e, "_Near_")) ++g_near_falls;
  else if (!std::strncmp(e, "Play_Loud_excited", 17) || !std::strncmp(e, "Play_Cheer_wd_wild", 18)) ++g_big_cheers;
  else if (!std::strncmp(e, "Play_MUS_", 9)) ++g_themes;
}

void MatchSoundsUpdate(PPCContext& ctx, uint8_t* base) {
  static uint32_t last = 0;
  const int32_t frames = int32_t(Rd32(base + kFrames));
  const int seconds = std::clamp<int>(REXCVAR_GET(match_entry_theme), 0, 60);
  const bool crowd = REXCVAR_GET(match_crowd);
  const bool on = (seconds || crowd) && InMatch() && frames > 0 && !Rd32(base + kMatchOver) && !P2POnlineMode();
  if (!on) {
    StopTheme(ctx, base);
    last = 0;
    return;
  }
  const uint32_t frame = uint32_t(frames);
  const bool fresh = !last || frame < last;
  if (fresh || (g_theme.until && frame >= g_theme.until)) StopTheme(ctx, base);
  last = frame;
  if (seconds) Entries(ctx, base, frame, fresh, seconds);
  if (crowd) Crowd(ctx, base, frame, fresh);
}

}  // namespace svr2011
