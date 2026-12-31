// HCTP rooms: HCTP's match music and each room's ambience (re/re_audio.md; files made by hctp_music.py from the
// player's own disc - never in the repo or a release).
//
//  - music: HCTP's 16-track match playlist (hctp.txt 'music <folder relative to the mod> vol=<v>'): slots 0-3
//    and 4-15 shuffled apart (HCTP bgm_oder_mix), each track once, then the next; one voice for the whole match,
//    NOT restarted at a door (HCTP keeps it); level = the game's music setting x v (HCTP: 112/128 in 30-35).
//  - ambience: the room's loop ('amb <room> <wav> vol=<v>'), looped whole; at a door it fades over the door
//    scene's black (HCTP fades it as the move starts) and the next room's starts when that room is current;
//    level = the SFX setting x v.
//  - a paused match (the game's own Pause_start / Pause_ALL_Audio, its frame counter standing 0.3 s) pauses both.
//  - the match's end: the counter stands too, but nothing is paused: both play on under the result, as in HCTP (its
//    players run until the match sequence ends, the picture black by then); the game's own Stop_Menu_Music, at the
//    wipe out of the match, ends them (AudioEvent). The room's unload and a reload stop whatever is left (AudioStop).
// Calls (the core, one line each): AudioLoad(dir) in LoadRoom, UpdateAudio(base) beside UpdateFx, AudioDoor() when
// the door scene's fade to black starts, AudioStop("end") at the room's unload / before a reload.
// Local only: nothing here touches the match (own random numbers, not RoomRand: netplay draws stay equal).
// Every start / next / loop / fade / stop is logged ("hctp: music ...", "hctp: amb ...") - muted tests read those.

#include "hctp.h"
#include "jukebox.h"
#include "slobber_anywhere.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <mutex>
#include <random>
#include <set>
#include <tuple>
#include <sstream>
#include <vector>

#include <rex/audio/downmix.h>
#include <rex/system/thread_state.h>

#include "../backstage_access.h"
#include "../media_mods.h"
#include "../music.h"
#include "../weapon_mods.h"
#include "../weapon_sounds.h"

REX_EXTERN(sub_8269DFB0);  // (root, tag) -> the component's node, +24 the component
REX_EXTERN(sub_82193380);  // (a man's 'CPRO', message) -> 1: his entrance's music: +0 0 a theme / 254 a playlist, +4 its number, +8 its name
REX_EXTERN(sub_821664B0);  // (message): the match's end plays the winner's theme by it; it starts again when it ends, until ...
REX_EXTERN(sub_82166520);  // (0: with the game's fade, 1: at once) ... this stops it

namespace svr2011::hctp {
namespace {

constexpr uint32_t kSoundMgr = 0x82EC4C18;  // -> +36: the volume floats (music, -, SFX, voice): media_mods.cpp
constexpr double kFadeSeconds = 0.8;         // (HCTP FadeStop(50))
constexpr double kDoorHold = 4.0;            // after a door fade: this room's loop stays off this long unless the room changes
constexpr double kPauseSeconds = 0.3;        // paused by the game and the match frame standing this long (wall clock)
constexpr double kEndFade = 0.5;             // the wipe out of the match (HCTP's picture goes black in its last 30 updates)

struct Amb {
  std::filesystem::path file;
  float vol = 1.0f;
  double seconds = 0;  // (the WAV's length: data bytes / byte rate)
};

std::filesystem::path g_music_dir;
float g_music_vol = 1.0f;
// SYM's matches have one song, by chance and looped, the same in every room (SetBackGroundMusic 0x20e480: rand() % 100 against the table
// 0x399310). music.txt says so: 'mode=one-loop', 'weights=<n> ..' and 'loop<n>=<from> <to>' in seconds; HCTP's has none of these lines.
struct OneSong {
  bool on = false;
  std::vector<double> weights;    // (song n's; a song without one is not drawn)
  std::map<int, double> seconds;  // (song n's length: for the log only)
};
OneSong g_one;
double g_song_seconds = 0;  // (of the one that plays, 0: not known)
int g_song_loops = 0;
bool g_door_se = true;  // (hctp.txt doorse=on|off)
bool g_floor_se = true;  // (hctp.txt floorse=on|off: HCTP's steps and falls instead of 2011's)
std::map<int, Amb> g_amb;  // room -> its loop
struct WeaponSes {
  int hit = 0, drop = 0;
  int broken = 0;      // (0: breaking stays silent, as in HCTP)
  bool steps = false;  // (a man walking with it is heard)
};
int g_cart_hit = 32;    // (the shopping cart, a prop here: 'wepse cart <hit se> <drop se>'; HCTP's row is 32, 0 [C])
std::map<uint32_t, WeaponSes> g_wepse;  // weapon id -> its sounds in the room's game
std::map<uint32_t, std::chrono::steady_clock::time_point> g_wep_down;  // weapon object -> its last landing event
std::map<int, std::vector<Amb>> g_amb_extra;  // room -> further loops on top (room 35: its water, SE 319)
std::vector<int> g_extra_h;                   // (their voices, while the room's bed plays)
// The song's echo ('musicecho <room> <folder in the music folder> vol=<d / 127>'): the song goes on through the doors, the
// rooms' echoes differ, so it is a file of its own, played along with the song at the room's depth.
std::map<int, std::pair<std::string, float>> g_echo;  // room -> {folder, depth}
struct Echo {
  int h;
  std::string kind;
};
std::vector<Echo> g_echoes;       // this song's (one per folder the row's rooms name; silent where the room has another)
std::vector<int> g_echo_tails;    // the last song's, ringing out
int g_echo_room = -1;
double g_echo_hold = 0;           // (seconds until song and echo are let go together, both opened and paused till then)
double g_echo_log = 0;            // (seconds until their offset is logged)
constexpr double kEchoHold = 0.25;
int g_music_h = -1, g_amb_h = -1, g_amb_room = -1, g_track = 0, g_vol_t = 0;
double g_amb_fade = 0;      // (seconds of the door fade left; 0: none)
double g_amb_play = 0;    // (seconds the current loop has played, pauses left out)
int g_amb_door_room = -1;     // (the room a door fade left: not restarted while it is still current)
double g_amb_door_hold = 0;   // (seconds left of that hold)
int g_amb_loops = 0;
bool g_paused = false, g_on = false;
bool g_game_paused = false;    // (between the game's Pause_ and Resume_ sound events)
uint32_t g_game_pause_at = 0;  // (the match frame last seen then)
// The winner's scene (AudioWinner): his theme and the cheer, on their own from the match's sounds.
struct Winner {
  int song = -1, cheer = -1;  // (host voices)
  float cheer_vol = 1.0f;
  bool game = false;          // (a theme of the game's own, on its own player)
  bool paused = false;
  double fade = -1;           // (seconds of the last fade left; -1: not yet)
  int wipe = -1;              // (WipeState as last seen)
  bool on() const { return song >= 0 || cheer >= 0 || game; }
};
Winner g_win;
constexpr double kWinnerFade = 1.5;  // (FadeStop(90) at the scene's end)
bool g_held_stopped = false;         // (the match's own muted music has been stopped)
double g_end_fade = -1;        // (the match is over: seconds of the last fade left; 0: silent until the unload; -1: not over)
uint32_t g_last_frame = 0;
std::vector<int> g_order;
// A stage change (AudioRestart, SYM's: HCTP's song goes on through its doors): the song fades, stays off while the room is
// the same, and starts again from its beginning in the next one.
constexpr double kRestartFade = 1.0, kRestartWait = 20.0;  // (60 updates; guard: no new room by then -> it starts again there)
std::filesystem::path g_song;  // (the song that plays or last played)
double g_restart = -1;         // (seconds since the call, pauses left out; -1: none under way)
int g_restart_room = -1;       // (the room it was called in)
// HCTP's Slobber Knocker ANYWHERE: its gates are HCTP's ordinary ones, the song goes on through them [C re_audio.md 1.1]. Ours load a new match there.
// SYM's course has SYM's gates: the song fades (AudioRestart) and the next room has the SAME one from its start; one draw for the whole course
// [C 0x14bd50, 0x134978: sym-audio].
int g_course_next = 0;         // (the room after this one, as last seen in play; 0: no such match, or its last room)
bool g_same_song = false;      // (the next song to start is g_song again, no new draw)
// place sounds (stage 2): (room, se, variant) -> wav; act -> its op-192 keys {HCTP frame, se, variant}
std::map<std::tuple<int, int, int>, std::vector<std::filesystem::path>> g_se;  // (several files: SYM's versions of it, Version)
std::map<uint32_t, std::vector<std::array<int, 3>>> g_actse;
std::map<int, float> g_se_vol;
std::vector<int> g_se_loops;  // (looped place sounds: AudioStop ends any still running)  // (a placed sound's level before distance: SeMove re-weighs it)
float g_ear[3] = {};
bool g_ear_set = false;
std::chrono::steady_clock::time_point g_music_t0, g_frame_t, g_call_t;
double g_music_paused = 0;  // (seconds the current track spent paused: the test cut leaves them out)
std::mt19937 g_rng{std::random_device{}()};

// ---- 2011's own steps, falls and weapon bumps in an HCTP room
// 2011 posts them by name (misc.pac BATS/INIT e6/3 + /4: per act {sound, frame}; 101-114 "walk" ... "heel"), as HCTP's
// acts carry theirs (op 192), but by its own ear: a sound at nearly every foot. In HCTP [C, the acts of both games]:
//  - walking has no sound (acts 70-77, the same numbers in both games: 2011 has two steps a turn, HCTP none);
//  - running has two a turn (acts 50, 51, on the same frames in both): SE 2;
//  - in the acts both games have, where HCTP has a sound at a 2011 step it is mostly SE 2; the heel and the rubbing
//    foot have none of their own. An act only 2011 has gets the same [L];
//  - a fall backstage is SE 33.
// The hook only notes them (which thread it runs on is not known); UpdateAudio plays them, with the man's floor.
enum class Floor { None, Step, Run, Stamp, Quiet, Fall };
Floor FloorKind(const char* e) {
  static const std::map<std::string, Floor> names = {
      {"walk", Floor::Step},          {"start_walk", Floor::Step},        {"stop_walk", Floor::Step},
      {"FS_backstage", Floor::Step},  {"land", Floor::Step},              {"run", Floor::Run},
      {"start_run", Floor::Run},      {"stop_run", Floor::Run},           {"FS_backstage_Run", Floor::Run},
      {"land_high_place", Floor::Stamp}, {"land_top_rope", Floor::Stamp}, {"Big_one_leg_step", Floor::Stamp},
      {"big_both_leg_step", Floor::Stamp}, {"heel", Floor::Quiet},        {"rubbing", Floor::Quiet},
      {"rubbing_very_short", Floor::Quiet}};
  if (!std::strncmp(e, "drop_to_", 8) || !std::strncmp(e, "pound_from_", 11)) return Floor::Fall;
  const auto it = names.find(e);
  return it != names.end() ? it->second : Floor::None;
}
constexpr uint32_t kManSound = 0xBBA;  // (a man's sound object: this + his slot)
struct FloorEvent {
  int slot;
  Floor kind;
};
struct Loose {  // a weapon out of a man's hands
  uint32_t w, id;
  uint32_t at;  // (match frame: what the game gets told may not hang on the PC's clock - online)
};
std::mutex g_floor_mu;
std::vector<FloorEvent> g_floor;  // (noted by the hook, played by FloorSounds)
std::array<uint32_t, 8> g_in_hand = {};  // (weapon object in each man's hand at the last look)
std::vector<Loose> g_loose;       // (the last few let go, newest last)
std::vector<uint32_t> g_landed;   // (weapons 2011 has just let bump on the floor)
constexpr uint32_t kWeaponObjects = 0x82DE0220;

float Setting(uint8_t* base, int index) {  // 0 music, 2 SFX
  const uint32_t mgr = Rd32(base + kSoundMgr);
  if (!mgr) return 1.0f;
  const uint32_t vols = Rd32(base + mgr + 36);
  if (!vols) return 1.0f;
  const float v = RdF(base + vols + index * 4);
  return v >= 0.0f && v <= 1.0f ? v : 1.0f;
}

double WavSeconds(const std::filesystem::path& f) {
  std::ifstream in(f, std::ios::binary);
  char h[12];
  if (!in.read(h, 12) || std::memcmp(h, "RIFF", 4) || std::memcmp(h + 8, "WAVE", 4)) return 0;
  uint32_t rate = 0, data = 0;
  char id[4];
  uint32_t n;
  while (in.read(id, 4) && in.read(reinterpret_cast<char*>(&n), 4)) {
    if (!std::memcmp(id, "fmt ", 4)) {
      char fmt[16] = {};
      in.read(fmt, std::min<uint32_t>(n, 16));
      std::memcpy(&rate, fmt + 8, 4);  // (byte rate)
      in.seekg(std::streamoff(n > 16 ? n - 16 : 0), std::ios::cur);
    } else if (!std::memcmp(id, "data", 4)) {
      data = n;
      break;
    } else {
      in.seekg(n + (n & 1), std::ios::cur);
    }
  }
  return rate ? double(data) / rate : 0;
}

// A line's vol= above 1 (room 36's music, 1.47: HCTP's arena level): a voice's volume stops at 1, so what is over goes
// into the file's gain at its start (Gain), and the volume carries the rest (Level).
float Gain(float vol) { return vol > 1.0f ? 20.0f * std::log10(vol) : 0.0f; }
float Level(uint8_t* base, int setting, float vol) { return Setting(base, setting) * std::min(vol, 1.0f); }

int RoomNow() { return World() ? Cur().number : HctpRoom(); }

void Shuffle() {
  g_order.clear();
  for (int i = 0; i < 16; ++i) g_order.push_back(i);
  std::shuffle(g_order.begin(), g_order.begin() + 4, g_rng);
  std::shuffle(g_order.begin() + 4, g_order.end(), g_rng);
  g_track = 0;
}

// ---- the room's echo on 2011's own sounds (ALL-54): voices, hits, falls. HCTP's sound chip gives it to all it plays; ours have it in their
// files, the game's mix gets it here, on its way out (sub_82D11398's frame, below; the same place on every system). It is the chip's own
// loop, 24 kHz, with the disc's numbers for its type: chip.txt beside that type's echoes of the songs (hctp_echo.py; without it: no echo).
struct Chip {
  std::array<int, 20> at{};  // (places in the chip's memory, in samples)
  int d1 = 0, d2 = 0;
  float iir = 0, c1 = 0, c2 = 0, c3 = 0, c4 = 0, wall = 0, a1 = 0, a2 = 0, in_l = 0, in_r = 0;
};
constexpr uint32_t kChipCells = 1u << 18;  // (a place is under 65536 x 4)
std::map<std::filesystem::path, Chip> g_chips;  // (by its file; an entry stays: the sound's thread reads it)
std::atomic<const Chip*> g_chip{nullptr};
std::atomic<float> g_chip_depth{0.0f};

class ChipEcho {
 public:
  // One frame of the game's mix: six channels of 256 big-endian floats each, 48 kHz, front left and right first.
  void Frame(uint8_t* frame) {
    const Chip* chip = g_chip.load(std::memory_order_acquire);
    const float to = chip ? g_chip_depth.load(std::memory_order_relaxed) : 0.0f;
    if (chip && chip != chip_) Quiet(), chip_ = chip;
    if (!chip_ || (to == 0.0f && depth_ == 0.0f)) {
      if (rings_) Quiet();
      return;
    }
    if (cells_.empty()) cells_.resize(kChipCells);
    const auto get = [&](int c, int i) {
      uint32_t v;
      std::memcpy(&v, frame + 1024 * c + 4 * i, 4);
      return std::bit_cast<float>(__builtin_bswap32(v));
    };
    const auto add = [&](int c, int i, float x) {
      const uint32_t v = __builtin_bswap32(std::bit_cast<uint32_t>(get(c, i) + x));
      std::memcpy(frame + 1024 * c + 4 * i, &v, 4);
    };
    float loud = 0;
    const float from = depth_;
    for (int i = 0; i < 256; i += 2) {
      float in[2];
      for (int s = 0; s < 2; ++s) {  // (what comes from the middle and the back is heard on its side)
        const auto side = [&](int k) { return get(s, k) + 0.7071f * (get(2, k) + get(4 + s, k)); };
        const float a = side(i), b = side(i + 1);
        in[s] = 0.25f * before_[s] + 0.5f * a + 0.25f * b;  // (48 -> 24 kHz)
        before_[s] = b;
        if (!std::isfinite(in[s])) in[s] = before_[s] = 0;
        loud = std::max(loud, std::fabs(in[s]));
      }
      float out[2];
      Step(in[0], in[1], out);
      const float g = from + (to - from) * float(i) / 256.0f;
      for (int s = 0; s < 2; ++s) {
        add(s, i, g * 0.5f * (last_[s] + out[s])), add(s, i + 1, g * out[s]);  // (24 -> 48 kHz)
        last_[s] = out[s];
        loud = std::max(loud, std::fabs(out[s]));
      }
    }
    depth_ = to;
    rings_ = true;
    // (nothing sent and nothing heard for as long as its memory is: it rests, before its numbers get too small to count with quickly)
    silent_ = loud < 1e-6f ? silent_ + 128 : 0;
    if (silent_ > 24000) Quiet(), depth_ = to;
  }

 private:
  void Quiet() {
    if (rings_) std::fill(cells_.begin(), cells_.end(), 0.0f);
    rings_ = false, silent_ = 0, depth_ = 0;
    for (int s = 0; s < 2; ++s) before_[s] = last_[s] = 0;
  }
  float& M(int at) { return cells_[(now_ + uint32_t(at)) & (kChipCells - 1)]; }
  void Step(float l, float r, float* out) {
    const Chip& c = *chip_;
    const auto& a = c.at;  // (mls mrs mlc1 mrc1 mlc2 mrc2 dls drs mld mrd mlc3 mrc3 mlc4 mrc4 dld drd mla1 mra1 mla2 mra2)
    ++now_;
    const auto wall = [&](int to, float in, int from) {
      const float p = M(to - 1);
      M(to) = Small((in + M(from) * c.wall - p) * c.iir + p);
    };
    const float li = l * c.in_l, ri = r * c.in_r;
    wall(a[0], li, a[6]), wall(a[1], ri, a[7]), wall(a[8], li, a[15]), wall(a[9], ri, a[14]);
    for (int s = 0; s < 2; ++s) {
      float x = c.c1 * M(a[2 + s]) + c.c2 * M(a[4 + s]) + c.c3 * M(a[10 + s]) + c.c4 * M(a[12 + s]);
      const auto pass = [&](int at, int d, float k) {
        const float old = M(at - d);
        x -= k * old;
        M(at) = x = Small(x);
        x = x * k + old;
      };
      pass(a[16 + s], c.d1, c.a1), pass(a[18 + s], c.d2, c.a2);
      out[s] = x;
    }
  }
  static float Small(float x) { return std::fabs(x) < 1e-12f ? 0.0f : std::clamp(x, -4.0f, 4.0f); }

  const Chip* chip_ = nullptr;
  std::vector<float> cells_;
  uint32_t now_ = 0;
  float depth_ = 0, before_[2] = {}, last_[2] = {};
  int silent_ = 0;
  bool rings_ = false;
};
ChipEcho g_chip_echo;  // (the sound's thread only)

const Chip* ChipOf(const std::string& kind) {
  const auto file = (g_music_dir / kind / "chip.txt").lexically_normal();
  if (const auto it = g_chips.find(file); it != g_chips.end()) return &it->second;
  std::ifstream in(file);
  std::array<uint32_t, 32> v{};
  for (std::string l; std::getline(in, l);) {
    if (l.rfind("chip=", 0) != 0) continue;
    std::istringstream s(l.substr(5));
    size_t n = 0;
    while (n < v.size() && (s >> std::hex >> v[n]) && v[n] < 65536) ++n;
    if (n < v.size()) break;
    const auto part = [&](size_t i) { return float(int16_t(v[i])) / 32768.0f; };
    Chip c;
    c.d1 = int(v[0] * 4), c.d2 = int(v[1] * 4);
    c.iir = part(2), c.c1 = part(3), c.c2 = part(4), c.c3 = part(5), c.c4 = part(6), c.wall = part(7), c.a1 = part(8), c.a2 = part(9);
    for (size_t i = 0; i < c.at.size(); ++i) c.at[i] = int(v[10 + i] * 4);
    c.in_l = part(30), c.in_r = part(31);
    return &(g_chips[file] = c);
  }
  return nullptr;
}
// The room that is current now (-1: none): its echo on the game's own sounds.
void GameEcho(int room) {
  const auto it = g_echo.find(room);
  const Chip* chip = it == g_echo.end() || g_music_dir.empty() ? nullptr : ChipOf(it->second.first);
  const float depth = chip ? std::min(it->second.second, 1.0f) : 0.0f;
  if (chip) g_chip.store(chip, std::memory_order_release);  // (else the last one fades out)
  if (depth != g_chip_depth.exchange(depth))
    REXLOG_INFO("hctp: echo on the game's own sounds: {} {:.3f}", chip ? it->second.first : "none", depth);
}

void MusicLevel(uint8_t* base, float f) {
  if (g_restart >= 0) f *= float(std::clamp(1.0 - g_restart / kRestartFade, 0.0, 1.0));
  if (g_music_h >= 0) svr2011::HostSoundVolume(g_music_h, Level(base, 0, g_music_vol) * f);
  const auto it = g_echo.find(RoomNow());
  for (const Echo& e : g_echoes)
    svr2011::HostSoundVolume(e.h, it != g_echo.end() && it->second.first == e.kind
                                      ? Setting(base, 0) * g_music_vol * it->second.second * f : 0.0f);
}

void MusicPause(bool paused) {
  if (g_music_h >= 0) svr2011::HostSoundPause(g_music_h, paused);
  for (const Echo& e : g_echoes) svr2011::HostSoundPause(e.h, paused);
}

void EchoStop() {
  for (const Echo& e : g_echoes) svr2011::HostSoundStop(e.h);
  for (int h : g_echo_tails) svr2011::HostSoundStop(h);
  g_echoes.clear(), g_echo_tails.clear(), g_echo_hold = g_echo_log = 0;
}

// The new song's echoes: opened beside it, all held, then let go together (UpdateAudio): opening takes each its own time.
void EchoStart(const std::filesystem::path& song) {
  std::set<std::string> kinds;
  for (const auto& [room, e] : g_echo) kinds.insert(e.first);
  for (const std::string& kind : kinds) {
    const auto f = g_music_dir / kind / song.filename();
    if (!std::filesystem::exists(f)) continue;
    const int h = svr2011::HostSoundStart(f, false, 0.0f);
    if (h >= 0) g_echoes.push_back({h, kind});
    REXLOG_INFO("hctp: music echo {}/{} handle {}", kind, song.filename().string(), h);
  }
  if (g_echoes.empty()) return;
  MusicPause(true);
  g_echo_hold = kEchoHold;
}

void ReadOneSong() {
  g_one = {};
  std::ifstream in(g_music_dir / "music.txt");
  for (std::string l; std::getline(in, l);) {
    if (l.rfind("mode=one-loop", 0) == 0) {
      g_one.on = true;
    } else if (l.rfind("weights=", 0) == 0) {
      std::istringstream s(l.substr(8));
      for (double w; s >> w;) g_one.weights.push_back(std::max(w, 0.0));
    } else if (int n = 0, end = 0; std::sscanf(l.c_str(), "loop%d=%n", &n, &end) == 1 && end > 0) {
      std::istringstream s(l.substr(size_t(end)));
      if (double from = 0, to = 0; s >> from >> to) g_one.seconds[n] = to - from;
    }
  }
  if (g_one.weights.empty()) g_one.on = false;
}

void SongStart(uint8_t* base, const std::filesystem::path& f, const char* what) {
  if (g_music_h >= 0 && svr2011::HostSoundActive(g_music_h)) {  // (cut short: its echo with it)
    svr2011::HostSoundStop(g_music_h);
    EchoStop();
  }
  for (const Echo& e : g_echoes) g_echo_tails.push_back(e.h);
  g_echoes.clear();
  g_song = f, g_song_loops = 0;
  g_music_h = svr2011::HostSoundStart(f, g_one.on, Level(base, 0, g_music_vol), Gain(g_music_vol));
  if (g_music_h >= 0) svr2011::JukeboxHold(true);  // (2011's own match music muted under it)
  g_music_t0 = std::chrono::steady_clock::now(), g_music_paused = 0;
  REXLOG_INFO("hctp: music {} {} handle {} vol {:.2f}", what, f.filename().string(), g_music_h,
              Setting(base, 0) * g_music_vol);
  if (g_music_h >= 0) EchoStart(f);
  MusicLevel(base, 1.0f);
}

// SYM's song: drawn at the match's start, the same again after that. Our own chance, never the match's (online each side may have another song).
void PlayOneSong(uint8_t* base, const char* what) {
  const auto file = [](int n) { return g_music_dir / fmt::format("bgm{:02d}.mp3", n); };
  if (!std::strcmp(what, "start") || g_song.parent_path() != g_music_dir) {
    std::vector<double> w = g_one.weights;
    double sum = 0;
    for (size_t i = 0; i < w.size(); ++i) sum += std::filesystem::exists(file(int(i))) ? w[i] : (w[i] = 0);
    if (sum <= 0) {
      REXLOG_WARN("hctp: music: no song in {}", g_music_dir.string());
      g_music_dir.clear();
      return;
    }
    const int n = std::discrete_distribution<int>(w.begin(), w.end())(g_rng);
    const auto len = g_one.seconds.find(n);
    g_song = file(n), g_song_seconds = len != g_one.seconds.end() ? len->second : 0;
  }
  const std::filesystem::path song = g_song;
  SongStart(base, song, what);
}

void NextTrack(uint8_t* base, const char* what) {
  if (g_music_dir.empty()) return;
  if (g_one.on) return PlayOneSong(base, what);
  if (g_order.empty() || g_track >= int(g_order.size())) Shuffle();
  for (int tries = 0; tries < 16; ++tries) {
    const auto f = g_music_dir / fmt::format("bgm{:02d}.mp3", g_order[g_track]);
    g_track = (g_track + 1) % 16;
    if (!std::filesystem::exists(f)) continue;
    SongStart(base, f, what);
    return;
  }
  REXLOG_WARN("hctp: music: no track in {}", g_music_dir.string());
  g_music_dir.clear();
}

// A stage change under way, once an update while not paused: the fade, the silence, the same song in the new room.
void RestartStep(uint8_t* base, double dt) {
  g_restart += dt;
  const bool moved = RoomNow() != g_restart_room;
  if (!moved && g_restart < kRestartWait) {
    if (g_restart < kRestartFade) {
      MusicLevel(base, 1.0f);
    } else if (g_music_h >= 0) {
      svr2011::HostSoundStop(g_music_h);
      g_music_h = -1;
      EchoStop();
    }
    return;
  }
  if (!moved) REXLOG_INFO("hctp: music: no new room in {:.0f} s", kRestartWait);
  if (g_music_h >= 0) svr2011::HostSoundStop(g_music_h);
  g_music_h = -1;
  EchoStop();
  g_restart = -1;
  SongStart(base, g_song, "restart");
}

void AmbStop(const char* why) {
  for (int h : g_extra_h) svr2011::HostSoundStop(h);
  g_extra_h.clear();
  if (g_amb_h >= 0) {
    svr2011::HostSoundStop(g_amb_h);
    REXLOG_INFO("hctp: amb stop {} ({})", g_amb_room, why);
  }
  g_amb_h = -1, g_amb_fade = 0;
}

void AmbStart(uint8_t* base, int room) {
  AmbStop("switch");
  g_amb_room = room, g_amb_loops = 0;
  const auto it = g_amb.find(room);
  if (it == g_amb.end()) return;
  const float v = Setting(base, 2) * it->second.vol;
  g_amb_h = svr2011::HostSoundStart(it->second.file, true, Level(base, 2, it->second.vol), Gain(it->second.vol));
  g_amb_play = 0;
  REXLOG_INFO("hctp: amb start {} {} handle {} vol {:.2f}", room, it->second.file.filename().string(), g_amb_h, v);
  if (const auto ex = g_amb_extra.find(room); ex != g_amb_extra.end())
    for (const Amb& m : ex->second) {
      const int h = svr2011::HostSoundStart(m.file, true, Level(base, 2, m.vol), Gain(m.vol));
      g_extra_h.push_back(h);
      REXLOG_INFO("hctp: amb start {} {} handle {} vol {:.2f} (layer)", room, m.file.filename().string(), h,
                  Setting(base, 2) * m.vol);
    }
}

}  // namespace

// ---- the winner's scene after a match (ALL-51). HCTP [C CEventBGM::StartDoramock 0x2b5e10]: as the scene starts, the music of the
// winner's own record, looped, and the cheer 0x12F - BG_ENV.AFS entry 3, looped, at the beds' level (0x1ae450); as it ends FadeStop(90).
// Ours: his theme in this game, looped - his victory track, a USER PLAYLIST's song, else the game's own by its number; the cheer is
// hctp.txt's 'amb 0' line (no room has that number), without it there is none. The caller is victory.cpp: no scene, no sound.
namespace {

// A call into the game, on its own thread only. -> r3
template <class F>
uint32_t GameCall(uint8_t* base, F fn, uint32_t r3, uint32_t r4 = 0) {
  auto* state = rex::runtime::ThreadState::Get();
  if (!state || !state->context()) return 0;
  PPCContext& ctx = *state->context();
  const PPCContext saved = ctx;
  ctx.r1.u64 = saved.r1.u32 - 512;
  ctx.r3.u64 = r3, ctx.r4.u64 = r4, ctx.r5.u64 = 0, ctx.r6.u64 = 0, ctx.r7.u64 = 0;
  fn(ctx, base);
  const uint32_t answer = ctx.r3.u32;
  ctx = saved;
  return answer;
}

uint8_t* g_win_base = nullptr;

void WinnerSilence(const char* why) {
  if (!g_win.on()) return void(g_win = {});
  if (g_win.song >= 0) svr2011::HostSoundStop(g_win.song);
  if (g_win.cheer >= 0) svr2011::HostSoundStop(g_win.cheer);
  if (g_win.game) GameCall(g_win_base, sub_82166520, 0);
  g_win = {};
  REXLOG_INFO("hctp: winner: sound stop ({})", why);
}

void WinnerPause(bool paused) {  // (the game's own theme pauses with the game)
  if (!g_win.on() || g_win.paused == paused) return;
  g_win.paused = paused;
  if (g_win.song >= 0) svr2011::HostSoundPause(g_win.song, paused);
  if (g_win.cheer >= 0) svr2011::HostSoundPause(g_win.cheer, paused);
}

// Once an update while the scene's sound plays: the options' levels, and the last fade.
void WinnerStep(uint8_t* base, double dt) {
  if (const int wipe = WipeState(base); wipe != g_win.wipe) {
    REXLOG_INFO("hctp: winner: the wipe {}", wipe == 0 ? "rests" : wipe == 1 ? "closes" : "covers the picture or opens");
    g_win.wipe = wipe;
  }
  if (g_win.paused) return;
  // (SYM leaves the cheer at its level while the picture and the theme fade, and cuts it at black: StopAllSE [C 0x3512e0]. So here: once the scene is
  // left and the picture is covered, or as the theme's fade ends with no wipe closing. HCTP fades it)
  if (Cur().game && g_win.fade >= 0 && g_win.cheer >= 0 && g_win.wipe == 2) {
    svr2011::HostSoundStop(g_win.cheer);
    g_win.cheer = -1;
    REXLOG_INFO("hctp: winner: the cheer is cut, the picture is covered ({:.2f} s of the fade left)", g_win.fade);
    if (!g_win.on()) return void(g_win = {});
  }
  if (g_win.fade >= 0 && (g_win.fade -= dt) <= 0) {
    if (!Cur().game || g_win.cheer < 0 || g_win.wipe != 1) return WinnerSilence("the scene is over");
    g_win.fade = 0;  // (SYM: the picture is about to be covered, the cheer waits for that)
  }
  if (g_win.fade < 0 && ++g_vol_t % 60 != 0) return;
  const float f = g_win.fade < 0 ? 1.0f : float(g_win.fade / kWinnerFade);
  if (g_win.song >= 0) svr2011::HostSoundVolume(g_win.song, Setting(base, 0) * f);
  if (g_win.cheer >= 0) svr2011::HostSoundVolume(g_win.cheer, Level(base, 2, g_win.cheer_vol) * (Cur().game ? 1.0f : f));
}

}  // namespace

void AudioStop(const char* why);
void FloorSounds(uint8_t* base);
void EndSilence();

// A gate of the course was taken since the last update in play (a restart goes back to its first room, or stays in the same). Two loads a gate.
bool CourseGoesOn() {
  if (!g_course_next || !AnywhereMatch() || AnywhereNextRoom() == g_course_next) return false;
  return svr2011::g_active_row != (AnywhereOwn() ? AnywhereFirstRow() : AnywhereOtherCourse()->FirstRow());
}

void AudioLoad(const std::string& dir) {
  // (never two voices of each; and a match started again after its end is not silent)
  const std::filesystem::path song_dir = g_music_dir.lexically_normal();
  const bool course = CourseGoesOn(), song_on = course && AnywhereOwn() && g_music_h >= 0 && g_end_fade < 0 && !g_win.on();
  g_same_song = course && !AnywhereOwn() && !g_song.empty();
  if (song_on) {
    const int song = std::exchange(g_music_h, -1);  // (all the rest ends as at any reload)
    auto echoes = std::exchange(g_echoes, {});
    auto order = std::exchange(g_order, {});
    const double hold = g_echo_hold, log = g_echo_log;
    const bool silent = g_paused && hold <= 0;
    AudioStop("reload");
    g_music_h = song, g_echoes = std::move(echoes), g_order = std::move(order), g_echo_hold = hold, g_echo_log = log;
    if (silent) MusicPause(false);  // (AudioStop has forgotten the pause)
  } else if (g_same_song || g_music_h >= 0 || g_amb_h >= 0 || !g_se_loops.empty() || g_end_fade >= 0 || g_win.on()) AudioStop("reload");
  g_restart = -1;  // (its song may be off just now, with nothing for AudioStop to stop)
  g_music_dir.clear(), g_echo.clear(), g_amb.clear(), g_amb_extra.clear(), g_music_vol = 1.0f, g_se.clear(), g_actse.clear(), g_wepse.clear(), g_cart_hit = 32, g_wep_down.clear(), g_ear_set = false, g_door_se = g_floor_se = true;
  {
    std::lock_guard lock(g_floor_mu);
    g_floor.clear(), g_loose.clear(), g_landed.clear(), g_in_hand = {};
  }
  std::ifstream in(std::filesystem::path(dir) / "hctp.txt");
  for (std::string l; std::getline(in, l);) {
    std::istringstream s(l);
    std::string k, a, b, c;
    s >> k;
    if (k == "music" && (s >> a)) {
      g_music_dir = std::filesystem::path(dir) / a;
      if ((s >> b) && b.rfind("vol=", 0) == 0) g_music_vol = std::clamp(float(std::atof(b.c_str() + 4)), 0.0f, 2.0f);
    } else if (k == "musicecho" && (s >> a >> b >> c) && c.rfind("vol=", 0) == 0) {
      g_echo[std::atoi(a.c_str())] = {b, std::clamp(float(std::atof(c.c_str() + 4)), 0.0f, 1.0f)};
    } else if (k == "amb" && (s >> a >> b)) {
      Amb m{std::filesystem::path(dir) / b};
      if ((s >> c) && c.rfind("vol=", 0) == 0) m.vol = std::clamp(float(std::atof(c.c_str() + 4)), 0.0f, 2.0f);
      if (!std::filesystem::exists(m.file)) {
        REXLOG_WARN("hctp: amb {}: {} missing", a, m.file.string());
        continue;
      }
      m.seconds = WavSeconds(m.file);
      if (const int r = std::atoi(a.c_str()); g_amb.count(r)) g_amb_extra[r].push_back(m);
      else g_amb[r] = m;
    } else if (k == "doorse=off") {
      g_door_se = false;
    } else if (k == "floorse=off") {
      g_floor_se = false;
    } else if (k == "se") {  // se <room> <se> <variant> <wav> [<SYM: its other versions> ..]
      int room = 0, se = 0, var = 0;
      if (s >> room >> se >> var) {
        std::vector<std::filesystem::path> files;
        for (std::string wav; s >> wav;) files.push_back(std::filesystem::path(dir) / wav);
        if (!files.empty()) g_se[{room, se, var}] = std::move(files);
      }
    } else if (k == "actse") {  // actse <2011 act> <HCTP frame> <se> <variant>
      uint32_t act = 0;
      int frame = 0, se = 0, var = 0;
      if (s >> act >> frame >> se >> var) g_actse[act].push_back({frame, se, var});
    } else if (k == "wepse") {  // wepse <weapon mod folder or 2011's weapon number> <hit se> <drop se> [<break se>] [steps]
      WeaponSes w;
      if (s >> a >> w.hit >> w.drop) {
        for (std::string more; s >> more;) {
          if (more == "steps") w.steps = true;
          else if (std::isdigit(uint8_t(more[0]))) w.broken = std::atoi(more.c_str());
        }
        if (a == "cart") g_cart_hit = w.hit;
        else if (const int id = std::isdigit(uint8_t(a[0])) ? std::atoi(a.c_str()) : svr2011::WeaponModId(a); id > 0) g_wepse[uint32_t(id)] = w;
      }
    }
  }
  if (!g_music_dir.empty() && !std::filesystem::exists(g_music_dir)) {
    REXLOG_WARN("hctp: music: {} missing", g_music_dir.string());
    g_music_dir.clear();
  }
  if (song_on && g_music_dir.lexically_normal() == song_dir) {
    REXLOG_INFO("hctp: music goes on through the gate ({})", g_song.filename().string());
  } else if (song_on) {
    AudioStop("reload");  // (another set's songs)
  }
  if (g_same_song && g_song.parent_path().lexically_normal() == g_music_dir.lexically_normal()) g_song = g_music_dir / g_song.filename();
  else g_same_song = false;
  ReadOneSong();
  REXLOG_INFO("hctp: audio: music {} ({:.3f}), its echo in {} room(s), {} ambience loop(s), {} place sound(s), {} act(s) with sound keys, {} weapon(s), door sounds {}",
              g_music_dir.empty() ? "none" : g_music_dir.string(), g_music_vol, g_echo.size(), g_amb.size(), g_se.size(), g_actse.size(), g_wepse.size(), g_door_se ? "on" : "off (as HCTP)");
}

void AudioDoor() {
  if (g_amb_h >= 0 && g_amb_fade <= 0) {
    g_amb_fade = kFadeSeconds;
    REXLOG_INFO("hctp: amb fade {} (door)", g_amb_room);
  }
}

void AudioRestart() {
  if (!g_on || g_music_h < 0 || g_end_fade >= 0 || g_restart >= 0) return;
  g_restart = 0, g_restart_room = RoomNow();
  REXLOG_INFO("hctp: music fade (stage change)");
}

void AudioStop(const char* why) {
  if (g_music_h >= 0) {
    svr2011::HostSoundStop(g_music_h);
    REXLOG_INFO("hctp: music stop ({})", why);
  }
  g_music_h = -1;
  WinnerSilence(why);
  g_held_stopped = false;
  EchoStop();
  for (int h : g_se_loops) svr2011::HostSoundStop(h);
  if (!g_se_loops.empty()) REXLOG_INFO("hctp: se loops stop {} ({})", g_se_loops.size(), why);
  g_se_loops.clear(), g_se_vol.clear();
  AmbStop(why);
  GameEcho(-1);
  g_amb_room = g_echo_room = -1, g_on = false, g_paused = false, g_order.clear();
  g_amb_door_room = -1, g_amb_door_hold = 0, g_end_fade = -1, g_restart = -1, g_game_paused = false;
  g_ear_set = false;  // (at the ring no room camera sets it: the rooms' weapons at full level there, not by the last room's camera)
  if (std::strcmp(why, "reload") != 0) svr2011::JukeboxHold(false);  // (a restart keeps it)
}

// The match is over and its last fade done: both off, nothing starts again before the room's unload or a reload.
void EndSilence() {
  g_end_fade = 0;
  if (g_music_h >= 0) {
    svr2011::HostSoundStop(g_music_h);
    REXLOG_INFO("hctp: music stop (match over)");
  }
  g_music_h = -1, g_restart = -1;
  EchoStop();
  AmbStop("match over");
}

void AudioWinner(uint8_t* base, uint32_t man) {
  WinnerSilence("a new scene");
  if (!g_on) {
    REXLOG_WARN("hctp: winner: no room's sound is on: none");
    return;
  }
  EndSilence();  // (the match's music and the bed, dead, as HCTP's EndSeane; also what is left of our own last fade)
  GameEcho(-1);  // (HCTP's scene is out of the room)
  if (!g_held_stopped) g_held_stopped = true, svr2011::JukeboxStopMatchMusic();  // (no songs of HCTP's here: 2011's own was heard)
  g_win_base = base;
  // his theme
  uint32_t id = 0, music = 255;
  std::u16string name;
  const uint32_t slots = Rd32(base + 0x82E3DDFC);
  for (uint32_t i = 0; man && slots && i < 6; ++i)
    if (Rd32(base + kChars + i * 4) == man) id = Rd32(base + slots + 132 + i * 52 + 16) / 100;
  auto* state = rex::runtime::ThreadState::Get();
  const uint32_t message = state && state->context() ? (state->context()->r1.u32 - 0x100) & ~15u : 0;  // (between our caller's frame and GameCall's)
  if (const uint32_t root = man && message ? Rd32(base + man + 2632) : 0)
    if (const uint32_t node = GameCall(base, sub_8269DFB0, root, 0x4350524F))
      if (const uint32_t pro = Rd32(base + node + 24); pro && GameCall(base, sub_82193380, pro, message)) {
        music = Rd32(base + message) == 254 ? 254 : Rd32(base + message + 4) & 0xFFFF;
        for (uint32_t i = 0; music == 254 && i < 40; ++i)
          if (const uint16_t c = svrfmt::Rd16(base + message + 8 + 2 * i)) name += char16_t(c);
          else break;
      }
  std::filesystem::path song;
  float db = 0.0f;
  const char* what = "none";
  if (id && svr2011::VictoryTrackOf(id, &song, &db)) what = "his victory track";
  else if (music == 254 && !(song = svr2011::GameUserSong(name)).empty()) what = "his song";
  if (!man) {  // (2011's own end task plays his theme: only let be heard here, and faded by AudioWinnerOver)
    what = "the game starts it itself";
    svr2011::JukeboxLetGoNow();
    g_win.game = true;
  } else if (!song.empty()) {
    g_win.song = svr2011::HostSoundStart(song, true, Setting(base, 0), db);
  } else if (music < 254) {
    what = "the game's own theme";
    svr2011::JukeboxLetGoNow();  // (it was muted with the match's music, stopped since the match's end: UpdateAudio)
    std::memset(base + message, 0, 0x58);
    Wr32(base + message + 4, music);
    g_win.game = true;
    GameCall(base, sub_821664B0, message);
  }
  // the cheer
  if (const auto it = g_amb.find(0); it != g_amb.end()) {
    g_win.cheer_vol = it->second.vol;
    g_win.cheer = svr2011::HostSoundStart(it->second.file, true, Level(base, 2, it->second.vol), Gain(it->second.vol));
  }
  REXLOG_INFO("hctp: winner: superstar {}, music {}: {}{}{} handle {}; cheer handle {}{}", id, music, what, song.empty() ? "" : " ", song.filename().string(),
              g_win.song, g_win.cheer, g_amb.count(0) ? "" : " (no 'amb 0' line)");
}

// The logo wipe between two pictures, the object at 0x82EC1AA0: its +60 is the wipe itself, whose +16 is 5 at rest and 0 while it closes; anything else:
// the picture is covered, or it opens again [C asm sub_825849E8: 0, 1, 2].
int WipeState(const uint8_t* base) {
  const uint32_t manager = Rd32(base + 0x82EC1AA0), wipe = manager ? Rd32(base + manager + 60) : 0;
  const uint32_t state = wipe ? Rd32(base + wipe + 16) : 5;
  return state == 5 ? 0 : state == 0 ? 1 : 2;
}

void AudioWinnerOver() {
  if (!g_win.on() || g_win.fade >= 0) return;
  WinnerPause(false);
  g_win.fade = kWinnerFade;
  if (g_win.game) GameCall(g_win_base, sub_82166520, 0), g_win.game = false;  // (the game's own fade for its own theme)
  REXLOG_INFO("hctp: winner: sound fade {:.1f} s", kWinnerFade);
  if (!g_win.on()) g_win = {};
  svr2011::JukeboxHold(false);  // (the menus' music is heard again)
}

// The game's own sound events, by name (HctpDropsSound below sees every one).
void AudioEvent(const char* e) {
  if (g_win.on()) {  // (the match is over and silent: only the scene's sound is left. The theme's own start has a Pause_start: not a pause)
    if (!std::strcmp(e, "Pause_ALL_Audio")) {
      if (g_win.fade >= 0) WinnerSilence("the load after the scene");  // (no updates left to fade in)
      else WinnerPause(true);
    } else if (!std::strcmp(e, "Pause_Resume") || !std::strcmp(e, "Resume_ALL_Audio")) {
      WinnerPause(false);
    }
    return;
  }
  if (!std::strcmp(e, "Stop_Menu_Music") && svr2011::JukeboxPosts()) return;  // (UpdateAudio's below, or a song's end)
  if (!std::strcmp(e, "Pause_start") || !std::strcmp(e, "Pause_ALL_Audio")) {
    g_game_paused = true, g_game_pause_at = g_last_frame;
    if (g_end_fade > 0) EndSilence();  // (the load after the match: the fade had no updates left to run in)
  } else if (!std::strcmp(e, "Pause_Resume") || !std::strcmp(e, "Resume_ALL_Audio")) {
    g_game_paused = false;
  } else if (!std::strcmp(e, "Stop_Menu_Music") && g_on && g_end_fade < 0 && g_last_frame > 0) {
    // (the game posts it at the wipe out of the match: b24_end30, 14 s after the counter stopped; the one before a match
    // comes before our start. The jukebox posts it too, at any time, for a menu song that is off: so only once the
    // counter has stood for a second, and never while paused - silent already, and the match may go on)
    if (g_paused || std::chrono::steady_clock::now() - g_frame_t < std::chrono::seconds(1)) return;
    if (AnywhereLeaving()) return;  // (a gate of a course: posted as he goes through, the match isn't over)
    REXLOG_INFO("hctp: the match is over: music and amb fade {:.1f} s (match frame {})", kEndFade, g_last_frame);
    g_end_fade = kEndFade;
    svr2011::JukeboxHold(false);  // (the menus' music is heard again once the stopped one has faded)
  }
}

void UpdateAudio(uint8_t* base) {
  if (!HctpRoomActive()) {
    g_course_next = 0;
    if (g_on) AudioStop("end");
    return;
  }
  if (Cur().set_up_frames < 30) return;  // (the room's first frames: as the effects' always-on rows)
  const auto now = std::chrono::steady_clock::now();
  const uint32_t frame = Rd32(base + kMatchFrames);
  if (!AnywhereLeaving()) g_course_next = AnywhereNextRoom();
  if (!g_on) {
    g_on = true, g_last_frame = frame, g_frame_t = g_call_t = now, g_game_paused = false;
    if (g_same_song || g_music_h >= 0) svr2011::JukeboxHold(false), svr2011::JukeboxHold(true);  // (a gate of a course: 2011's new match music is muted anew)
    if (g_music_h < 0) NextTrack(base, std::exchange(g_same_song, false) ? "restart" : "start");
  }
  const double dt = std::chrono::duration<double>(now - g_call_t).count();
  g_call_t = now;
  if (g_win.on()) return WinnerStep(base, dt);
  FloorSounds(base);
  // the match is decided: 2011's own match music, muted under ours all along, is stopped now:
  // for the winner's theme, 240 updates on, the game's music is let be heard again (its stop takes about 2 s)
  if (g_after_end == 0) g_held_stopped = false;
  else if (!g_held_stopped && g_end_fade < 0 && (g_music_h >= 0 || g_restart >= 0)) g_held_stopped = true, svr2011::JukeboxStopMatchMusic();
  // the match over: the last fade, then silence
  if (g_end_fade >= 0) {
    if (g_end_fade == 0) return;
    g_end_fade -= dt;
    if (g_end_fade <= 0) {
      EndSilence();
      return;
    }
    const float f = float(g_end_fade / kEndFade);
    MusicLevel(base, f);
    if (g_amb_h >= 0 && g_amb_fade <= 0) {
      svr2011::HostSoundVolume(g_amb_h, Level(base, 2, g_amb[g_amb_room].vol) * f);
      for (size_t i = 0; i < g_extra_h.size() && i < g_amb_extra[g_amb_room].size(); ++i)
        svr2011::HostSoundVolume(g_extra_h[i], Level(base, 2, g_amb_extra[g_amb_room][i].vol) * f);
    }
    return;
  }
  // pause: the game says so (AudioEvent) and the match frame has stood for kPauseSeconds of wall clock. The frame alone
  // is not enough: it stands from the pin on too, with the wrestlers still moving under the result (the user, 23 Dec:
  // "when the match ends the music just cuts to nothing").
  if (frame != g_last_frame) g_last_frame = frame, g_frame_t = now;
  if (g_game_paused && frame > g_game_pause_at + 30) g_game_paused = false;  // (guard: play goes on, no resume seen)
  // (paused until the frame moves again, not until the game's resume: leaving from the pause menu resumes its sounds
  // on the way out)
  const bool stands = frame != 0 && std::chrono::duration<double>(now - g_frame_t).count() >= kPauseSeconds;
  const bool paused = stands && (g_paused || g_game_paused);
  if (paused != g_paused) {
    g_paused = paused;
    MusicPause(paused);
    for (int h : g_echo_tails) svr2011::HostSoundPause(h, paused);
    if (!paused && g_echo_hold > 0) g_echo_hold = 0, g_echo_log = 2;  // (paused while they were held: let go now)
    if (g_amb_h >= 0) svr2011::HostSoundPause(g_amb_h, paused);
    for (int h : g_extra_h) svr2011::HostSoundPause(h, paused);
    REXLOG_INFO("hctp: music {} / amb {} (match frame {})", paused ? "pause" : "resume", paused ? "pause" : "resume",
                frame);
  }
  if (g_paused) {
    g_music_paused += dt;
    return;
  }
  // the song and its echo: let go together; their offset, once the voices have counted some of it
  if (g_echo_hold > 0 && (g_echo_hold -= dt) <= 0) MusicPause(false), g_echo_hold = 0, g_echo_log = 2;
  if (g_echo_log > 0 && (g_echo_log -= dt) <= 0) {
    g_echo_log = 0;
    const int64_t song = svr2011::HostSoundOrigin(g_music_h);
    for (const Echo& e : g_echoes)
      if (const int64_t echo = svr2011::HostSoundOrigin(e.h); song && echo)
        REXLOG_INFO("hctp: music echo {} runs {:+.1f} ms against its song", e.kind, double(echo - song) / 1000);
      else
        REXLOG_INFO("hctp: music echo {}: offset not known (song {}, echo {})", e.kind, song != 0, echo != 0);
  }
  std::erase_if(g_echo_tails, [](int h) { return !svr2011::HostSoundActive(h); });
  if (const int now_room = RoomNow(); now_room != g_echo_room) {
    g_echo_room = now_room;
    MusicLevel(base, 1.0f);
    if (const auto it = g_echo.find(now_room); it != g_echo.end())
      REXLOG_INFO("hctp: music echo room {}: {} {:.3f}", now_room, it->second.first, it->second.second);
    GameEcho(now_room);
  }
  // music: the next track when one ends (test aid SVR2011_TEST_HCTP_MUSIC_SECS=<n>: each cut after n s)
  static const int cut = std::getenv("SVR2011_TEST_HCTP_MUSIC_SECS") ? std::atoi(std::getenv("SVR2011_TEST_HCTP_MUSIC_SECS")) : 0;
  if (g_restart >= 0) {
    RestartStep(base, dt);
  } else if (!g_music_dir.empty()) {
    const double played = std::chrono::duration<double>(now - g_music_t0).count() - g_music_paused;
    const bool over = g_music_h < 0 || (played > 1.0 && !svr2011::HostSoundActive(g_music_h)) ||
                      (cut > 0 && played > cut);
    if (over) {
      NextTrack(base, "next");
    } else if (g_one.on && g_song_seconds > 1 && int(played / g_song_seconds) > g_song_loops) {
      g_song_loops = int(played / g_song_seconds);
      REXLOG_INFO("hctp: music loop {} {} (active {})", g_song.filename().string(), g_song_loops, svr2011::HostSoundActive(g_music_h));
    }
  }
  // ambience: the fade at a door, then the current room's loop
  if (g_amb_fade > 0) {
    g_amb_fade -= dt;
    if (g_amb_fade <= 0) {
      AmbStop("door");
      g_amb_door_room = g_amb_room, g_amb_door_hold = kDoorHold;  // (the room switch comes later in the scene's black)
      g_amb_room = -1;
    } else if (g_amb_h >= 0) {
      const float f = float(g_amb_fade / kFadeSeconds);
      svr2011::HostSoundVolume(g_amb_h, Level(base, 2, g_amb[g_amb_room].vol) * f);
      for (size_t i = 0; i < g_extra_h.size() && i < g_amb_extra[g_amb_room].size(); ++i)
        svr2011::HostSoundVolume(g_extra_h[i], Level(base, 2, g_amb_extra[g_amb_room][i].vol) * f);
    }
  }
  const int room = RoomNow();
  bool held = false;
  if (g_amb_door_hold > 0) {  // (the old room until the switch: silent; no switch within kDoorHold -> its loop again)
    g_amb_door_hold -= dt;
    held = room == g_amb_door_room && g_amb_door_hold > 0;
    if (!held) g_amb_door_hold = 0, g_amb_door_room = -1;
  }
  if (!held && room != g_amb_room && g_amb_fade <= 0) AmbStart(base, room);
  if (g_amb_h >= 0 && g_amb_fade <= 0) {
    const double len = g_amb[g_amb_room].seconds;
    if (len > 1) {
      g_amb_play += dt;
      if (int(g_amb_play / len) > g_amb_loops) {
        g_amb_loops = int(g_amb_play / len);
        REXLOG_INFO("hctp: amb loop {} {} (active {})", g_amb_room, g_amb_loops, svr2011::HostSoundActive(g_amb_h));
      }
    }
  }
  // the options' levels, live
  if (++g_vol_t % 60 == 0) {
    MusicLevel(base, 1.0f);
    if (g_amb_h >= 0 && g_amb_fade <= 0) {
      svr2011::HostSoundVolume(g_amb_h, Level(base, 2, g_amb[g_amb_room].vol));
      for (size_t i = 0; i < g_extra_h.size() && i < g_amb_extra[g_amb_room].size(); ++i)
        svr2011::HostSoundVolume(g_extra_h[i], Level(base, 2, g_amb_extra[g_amb_room][i].vol));
    }
  }
}

// -- place sounds (stage 2) ---------------------------------------------------------------------------------------

void SoundEar(float x, float y, float z) { g_ear[0] = x, g_ear[1] = y, g_ear[2] = z, g_ear_set = true; }

// HCTP PlaySE_FromAttribute (0x3ad790): 127 x (1 - sin(d / 2000 x pi/2)) from the camera, full under 200 (HCTP units).
// HCTP's mix [C]: a place sound leaves its driver at 85/127 (s_VolLV[3], -3.5 dB: PlayMsin 0x2e4180) against the match
// music at -6.5 dB (SetAdjustVolume 0x1597e0: -2 dB for the option, x 0x70/0x80 on CRI's dB scale). The music's files
// play here at -14.9 dB (hctp_music's gain, x 0.875), so a place sound's untouched sample comes in at -11.9 dB.
constexpr float kSeLevel = 0.254f;
constexpr float kShutBefore = 92.0f;  // (HCTP act frame: the leaves are all but shut, the picture nearly black)

// HCTP's curve: full under 200, silent at 2000 (HCTP units), on the ground plane only (GetKyoriXZ 0x1443a0) [C]
float Near(float x, float, float z, float* dist) {
  float d = 0;
  if (g_ear_set) d = std::sqrt((x - g_ear[0]) * (x - g_ear[0]) + (z - g_ear[2]) * (z - g_ear[2]));
  if (dist) *dist = d;
  if (Cur().game) return 1.0f;  // (SYM's sounds have no place: GameSE 0x1d5420 -> PlaySE 0x1c37f0 are given none, all are full from anywhere)
  return d <= 200.0f ? 1.0f : d >= 2000.0f ? 0.0f : 1.0f - std::sin(d / 2000.0f * kHalfPi);
}

// The sounds HCTP's room code plays with no object: always at full volume, from anywhere [C: the callers of 0x3ad790
// with object 0] - a taxi's explosion and hit, a car crushed and hit (33 in metal), the sandbag, the breaking wall,
// the shop glass, the extinguisher. An act's own key always has its man or object, so those fade with distance.
bool Everywhere(int se, int var) {
  return se == 109 || se == 110 || se == 111 || se == 138 || se == 140 || se == 154 || se == 157 || (se == 33 && var == 5);
}

// Which of a sound's versions: HCTP's have one, the first of the line. SYM (GetSearchSE 0x1d5900) takes rand() & 3 of its four places, and from an
// empty place goes on to the next that is filled, round again: of three the first comes twice as often. Our own chance, never the match's.
static size_t Version(const std::vector<std::filesystem::path>& files) {
  if (!Cur().game || files.size() < 2) return 0;
  const size_t n = g_rng() & 3;
  return n < files.size() ? n : 0;
}

static int PlaySeAt(uint8_t* base, int room, int se, int var, float x, float y, float z, bool loop, bool everywhere,
                    std::chrono::milliseconds again = std::chrono::milliseconds(250)) {
  if (!HctpRoomLoaded()) return -1;  // (not only awake: the rooms' weapons sound at the ring too, WeaponSound)
  auto it = g_se.find({room, se, var});
  if (it == g_se.end() && var) it = g_se.find({room, se, 0});
  if (it == g_se.end()) return -1;  // (silent in HCTP too: no list row / bank for this room)
  // (guard: the same sound near the same spot again within `again` is dropped - a caller firing every update (a
  // game pair move read as a car-part act, baseline b24_room31_320: 82 x 33.5 in 0.9 s, 54 without a voice) must
  // not empty the 16-voice pool the music and the beds share)
  if (!loop) {
    static std::map<std::tuple<int, int, int, int, int>, std::chrono::steady_clock::time_point> last;
    static int dropped = 0;
    const auto now = std::chrono::steady_clock::now();
    const auto id = std::make_tuple(room, se, var, int(std::floor(x / 16)), int(std::floor(z / 16)));
    if (const auto t = last.find(id); t != last.end() && now - t->second < again) {
      if (dropped++ % 50 == 0) REXLOG_INFO("hctp: se {}.{} again too soon - dropped ({} so far)", se, var, dropped);
      return -1;
    }
    last[id] = now;
    if (last.size() > 4096) last.clear();
  }
  float d = 0;
  const float near_k = Near(x, y, z, &d), k = everywhere ? 1.0f : near_k;
  if (k <= 0.0f && !loop) return -1;  // (a loop starts silent and comes up as it nears: SeMove)
  const float v = Setting(base, 2) * kSeLevel * k;
  const std::filesystem::path& file = it->second[Version(it->second)];
  const int h = svr2011::HostSoundStart(file, loop, v);
  if (g_se_vol.size() >= 64) std::erase_if(g_se_vol, [](const auto& v) { return !svr2011::HostSoundActive(v.first); });  // (each sound has its own number)
  if (h >= 0) g_se_vol[h] = 1.0f;
  if (h >= 0 && loop) g_se_loops.push_back(h);
  REXLOG_INFO("hctp: se {}.{} room {} at ({:.0f} {:.0f} {:.0f}) d {:.0f} vol {:.2f}{}{} handle {}{}", se, var, room, x, y, z, d, v,
              loop ? " loop" : "", everywhere ? " everywhere" : "", h, Cur().game ? " file " + file.filename().string() : "");
  return h;
}

int PlaySe(uint8_t* base, int se, int var, float x, float y, float z, bool loop) {
  int room = RoomNow();
  if (RideSe(se) && RideHome() >= 0 && !g_se.count({room, se, var})) room = 31;  // (its engine in another room: rideway.cpp)
  return PlaySeAt(base, room, se, var, x, y, z, loop, !loop && Everywhere(se, var));
}

bool FloorOn() {
  if (!g_floor_se || !HctpRoomActive()) return false;
  const int room = RoomNow();  // (a set without the samples keeps 2011's own)
  return g_se.count({room, 2, 0}) && g_se.count({room, 33, 0});
}

// A man who stays at the ring while the match is in a room (backstage access) keeps 2011's own sounds. By his place, not RoomMan: the
// hook's thread is not known, and RoomMan reads the arriving men's list. BackstageAccessRoomAt (the line, and who rides out past it on SYM's
// train) only compares numbers in places that never move: at worst one sound is the other game's. In a room's own match nobody is at a ring.
bool AtRing(const uint8_t* base, uint32_t f) {
  return !HctpRoomMatch() && !(f && svr2011::BackstageAccessRoomAt(base, RdF(base + f + 288), RdF(base + f + 296)));
}

// What the hook asks for every event: true = ours, not passed on.
bool FloorDrops(uint8_t* base, const char* event, uint32_t object) {
  if (std::strncmp(event, "Play_", 5) || !HctpRoomActive()) return false;
  const char* e = event + 5;
  const uint32_t slot = object - kManSound;
  if (slot < 8) {
    if (AtRing(base, Rd32(base + kChars + 4 * slot))) return false;
    if (const Floor k = FloorKind(e); k != Floor::None) {
      if (!FloorOn()) return false;
      std::lock_guard lock(g_floor_mu);
      if (g_floor.size() < 32) g_floor.push_back({int(slot), k});
      return true;
    }
    // (picking a weapon up is silent in HCTP: one with HCTP's sounds in his hand, or at his feet)
    if (g_wepse.empty() || std::strncmp(e, "PU_", 3)) return false;
    const uint32_t f = Rd32(base + kChars + 4 * slot);
    if (!f) return false;
    const uint32_t held = Rd32(base + f + 1828);
    for (uint32_t i = 0; i < 72; ++i) {
      const uint32_t w = Rd32(base + kWeaponObjects + 4 * i);
      if (!w || (held < 72 && held != i)) continue;
      const float dx = RdF(base + w + 288) - RdF(base + f + 288), dz = RdF(base + w + 296) - RdF(base + f + 296);
      if ((held == i || dx * dx + dz * dz < 30.0f * 30.0f) && g_wepse.count(Rd32(base + w + 80))) return true;
    }
    return false;
  }
  // (a weapon's bump, "trash_can_drop_2153": named by what it sounds as, not by the weapon - so it is taken for the one
  // last let go; WeaponSound has the same landing under another name, and only the first of the two sounds)
  if (g_wepse.empty() || !std::strstr(e, "_drop_")) return false;
  std::lock_guard lock(g_floor_mu);
  if (g_loose.empty() || Rd32(base + kMatchFrames) - g_loose.back().at > 300 ||  // (5 s)
      !g_wepse.count(g_loose.back().id))
    return false;
  g_landed.push_back(g_loose.back().w);
  return true;
}

// Room 36: is this man in the water? HCTP asks it for every man at every update and then gives him material 6 [C:
// CGmFloodObservation 709 - CheckInSurfaceOfWater 0x26d790, CGmSprayParticle 0x248234]: his hips' centre (part 1), as a
// ball of 4.5, on the water's plane (collision 2021: 10 over the floor, x -236..236, z -236..70 about the tower, 707,
// which stands on the room's zero point; ours is turned half round) and at most half of that under it [C 0x142140].
// So: hips 7.75 to 14.5 over the floor - standing and walking; a man lying there is dry in HCTP too.
bool InWater(uint8_t* base, uint32_t f) {
  if (RoomNow() != 36) return false;
  const uint32_t body = f ? Rd32(base + f + 304) : 0;
  if (!body) return false;
  for (const Prop& p : Cur().props) {
    if (p.hid != 707) continue;
    const float dx = RdF(base + body) - p.x, dz = RdF(base + body + 8) - p.z, root = RdF(base + f + 292);
    float y = RdF(base + body + 4);
    if (std::fabs(y - root) < 0.05f) y = root - 8.0f;  // (just placed: the body's place is his feet for a moment - camera.cpp)
    return y > -14.5f && y < -7.75f && std::fabs(dx) < 236.0f && dz > -70.0f && dz < 236.0f;
  }
  return false;
}

// The material an act's sound plays in [C PlaySE_FromAttribute 0x3ad790]: the man's, off the faces he touches (byte 1 of
// their attribute: HCTP's +0x181; 2011's stage collision keeps the same byte at +462, sub_821E5910, cleared each pass
// by sub_821E70C0; the rooms carry HCTP's numbers: 2 wood / grating, 6 wet, 9 metal), 1 = the plain floor when none.
// The man is known by his body's place, which is where his act's sounds are; an object has none of its own [L].
int MaterialOf(uint8_t* base, uint32_t f) {
  if (InWater(base, f)) return 6;
  int m = base[f + 462];
  if (m == 255) m = 0;
  if (const RoomGame* g = Cur().game; !m && g && g->floor) m = g->floor(base, f);
  return m ? m : 1;
}
int Material(uint8_t* base, float x, float y, float z) {
  for (uint32_t i = 0; i < 8; ++i) {
    const uint32_t f = Rd32(base + kChars + 4 * i);
    const uint32_t body = f ? Rd32(base + f + 304) : 0;
    if (!body || RdF(base + body) != x || RdF(base + body + 4) != y || RdF(base + body + 8) != z) continue;
    return MaterialOf(base, f);
  }
  return Cur().game ? 0 : 1;  // (in SYM an object's act sounds as on floor 0: GameSE without a man)
}

int CartHitSe() { return g_cart_hit; }
void WeaponSe(uint8_t* base, uint32_t w, int se) {
  const uint32_t body = Rd32(base + w + 304);
  if (!body) return;
  int room = RoomNow();  // (a weapon carried to a room whose bank lacks its sound - ours, not HCTP's - keeps its own)
  if (!g_se.count({room, se, 0}))
    for (const auto& [k, file] : g_se)
      if (std::get<1>(k) == se && std::get<2>(k) == 0) {
        room = std::get<0>(k);
        break;
      }
  PlaySeAt(base, room, se, 0, RdF(base + body), RdF(base + body + 4), RdF(base + body + 8), false, false);
}
// (2011 posts every bounce and the settling; HCTP's drop sounds once: the first after a second's quiet)
void WeaponDown(uint8_t* base, uint32_t w, int se) {
  const auto now = std::chrono::steady_clock::now();
  const auto last = g_wep_down.find(w);
  const bool again = last != g_wep_down.end() && now - last->second < std::chrono::seconds(1);
  g_wep_down[w] = now;
  if (!again) WeaponSe(base, w, se);
}

// HCTP's two sounds of each weapon (WPON/PROP: the third and fourth number = m_nHitSe, m_nDropSe 0x209ff8 / 0x20a00c [C]):
// the hit when it strikes a man (+0x3a0 of him, played by his damage), the drop once when it comes down (ExAction
// 0x20e3f4). 2011 names a weapon's sounds by its id (sub_825F6380) and has no name for a mod's (160 up): silent.
// ev: sub_825E69C0's {+0 the event, +8 the weapon's id, +12 its object}. True: one of ours.
bool WeaponSound(uint8_t* base, uint32_t ev) {
  if (!ev || g_wepse.empty() || !HctpRoomLoaded()) return false;
  const auto it = g_wepse.find(Rd32(base + ev + 8));
  const uint32_t w = Rd32(base + ev + 12), body = w ? Rd32(base + w + 304) : 0;
  if (it == g_wepse.end() || !body) return false;
  if (it->first < 160 && AtRing(base, w)) return false;  // (one of 2011's own weapons, named by its number: its own sounds at the ring)
  const uint32_t what = Rd32(base + ev);
  const bool hit = what == 0x1873B || what == 0x1873C;  // (strike, strike_weak)
  if (what == 0x18739 && it->second.broken) WeaponSe(base, w, it->second.broken);
  else if (hit) WeaponSe(base, w, it->second.hit);
  else if (what == 0x1874D) WeaponDown(base, w, it->second.drop);  // (it landed; the rest have no sound in HCTP)
  return true;
}
// Which weapons left a man's hands. FloorDrops answers the game by it, so it runs in the match's step
// (hctp_room.cpp), not in the drawn frame; everything else here is only heard.
void WeaponsLetGo(uint8_t* base) {
  std::lock_guard lock(g_floor_mu);
  for (uint32_t i = 0; i < 8; ++i) {
    const uint32_t f = Rd32(base + kChars + 4 * i), n = f ? Rd32(base + f + 1828) : ~0u;
    if (f && !RoomMan(base, f)) {  // (he waits at the ring: what he lets go there is 2011's, and one he left with is not let go)
      g_in_hand[i] = 0;
      continue;
    }
    const uint32_t w = n < 72 ? Rd32(base + kWeaponObjects + 4 * n) : 0;
    if (g_in_hand[i] && g_in_hand[i] != w) {
      bool there = false;  // (broken or gone: not on the floor)
      for (uint32_t k = 0; k < 72 && !there; ++k) there = Rd32(base + kWeaponObjects + 4 * k) == g_in_hand[i];
      if (there) g_loose.push_back({g_in_hand[i], Rd32(base + g_in_hand[i] + 80), Rd32(base + kMatchFrames)});
      if (g_loose.size() > 8) g_loose.erase(g_loose.begin());
    }
    g_in_hand[i] = w;
  }
}
// The steps, falls and bumps noted since the last update, in HCTP's sounds (FloorDrops above).
void FloorSounds(uint8_t* base) {
  std::vector<FloorEvent> events;
  std::vector<uint32_t> landed;
  {
    std::lock_guard lock(g_floor_mu);
    events.swap(g_floor), landed.swap(g_landed);
  }
  if (g_paused || DoorSceneActive()) return;  // (a room change is silent: ActSounds)
  for (const uint32_t w : landed)
    for (uint32_t k = 0; k < 72; ++k)
      if (Rd32(base + kWeaponObjects + 4 * k) == w)
        if (const auto it = g_wepse.find(Rd32(base + w + 80)); it != g_wepse.end()) WeaponDown(base, w, it->second.drop);
  static std::array<std::chrono::steady_clock::time_point, 8> last_step = {}, last_fall = {};
  static std::array<int, 3> count = {};  // (played, walking, no sound in HCTP)
  static int said = 0;
  const auto now = std::chrono::steady_clock::now();
  for (const FloorEvent& ev : events) {
    const uint32_t f = Rd32(base + kChars + 4 * uint32_t(ev.slot)), body = f ? Rd32(base + f + 304) : 0;
    if (!body) continue;
    const uint32_t act = Rd32(base + f + 212) & 0x7FFF;
    if (g_actse.count(act)) continue;  // (an act of HCTP's own, with its own sounds)
    if (const uint32_t kind = Rd32(base + f + 216); kind && kind < 0x10000 && g_actse.count(act | kind << 16)) continue;  // (HCTP's own hit reactions: act.cpp)
    const Pose pose = State(ev.slot).pose;
    const bool runs = pose == Pose::Run || pose == Pose::WhipRun || act == 59 || (act >= 50 && act <= 53);
    // (the armed walk, 2011's 20400: HCTP's 15030-15060 have steps for some weapon classes only [C]: the line's `steps`)
    const uint32_t in_hand = Rd32(base + f + 1828), held = in_hand < 72 ? Rd32(base + kWeaponObjects + 4 * in_hand) : 0;
    const auto arm = act == 20400 && held ? g_wepse.find(Rd32(base + held + 80)) : g_wepse.end();
    const bool walks = !runs && !(arm != g_wepse.end() && arm->second.steps) && ((act >= 70 && act <= 77) || pose == Pose::Walk || pose == Pose::Idle);
    int se = 0;
    if (ev.kind == Floor::Fall) se = 33;
    else if (ev.kind == Floor::Stamp) se = 3;
    else if (ev.kind != Floor::Quiet && !walks) se = 2;
    if (const RoomGame* g = Cur().game; g && g->step && (ev.kind == Floor::Step || ev.kind == Floor::Run)) {
      const int own = g->step(base, f, act, walks, se);
      if (!own || g_se.count({RoomNow(), own, MaterialOf(base, f)}) || g_se.count({RoomNow(), own, 0})) se = own;
    }
    ++count[se ? 0 : walks && ev.kind != Floor::Quiet ? 1 : 2];
    if (se) {
      // (one a man at a time: 2011 has toe and heel, shoulder and head apart, HCTP one sound; running, a step is 0.15 s)
      auto& last = ev.kind == Floor::Fall ? last_fall[ev.slot] : last_step[ev.slot];
      const auto gap = std::chrono::milliseconds(runs && ev.kind != Floor::Fall ? 100 : 250);
      if (now - last >= gap) {
        last = now;
        const int h = PlaySeAt(base, RoomNow(), se, MaterialOf(base, f), RdF(base + body), RdF(base + body + 4), RdF(base + body + 8),
                               false, false, runs ? gap : std::chrono::milliseconds(250));
        if (Cur().game && UpdateLogOn())  // (a SYM room's tests are muted: whose sound it was, and in which act)
          UpdateLogNote(fmt::format("floor sound {}.{} fighter {} act {}{} handle {}", se, MaterialOf(base, f), ev.slot, act, runs ? " running" : "", h));
      }
    }
    if (++said % 100 == 1)
      REXLOG_INFO("hctp: floor sounds: {} steps and falls in HCTP's sound, {} walking steps and {} others silent as in HCTP "
                  "(last: slot {} act {})", count[0], count[1], count[2], ev.slot, act);
  }
}

// A placed (looping) sound that moves - an engine, the helicopter: its level by the distance, each update.
void SeMove(uint8_t* base, int handle, float x, float y, float z) {
  if (handle < 0 || !g_se_vol.count(handle)) return;
  svr2011::HostSoundVolume(handle, Setting(base, 2) * kSeLevel * g_se_vol[handle] * Near(x, y, z, nullptr));
}

// Its pitch, in semitones off the file's own (the bike's engine, by its speed: rides.cpp).
void SePitch(int handle, float semitones) {
  if (handle >= 0) svr2011::HostSoundPitch(handle, std::pow(2.0f, semitones / 12.0f));
}

void StopSe(int handle) {
  if (handle < 0 || !g_se_vol.count(handle)) return;  // (AudioStop has ended it already)
  const bool was_loop = std::find(g_se_loops.begin(), g_se_loops.end(), handle) != g_se_loops.end();
  svr2011::HostSoundStop(handle), g_se_vol.erase(handle);
  REXLOG_INFO("hctp: se stop handle {}{}", handle, was_loop ? " (loop)" : "");
  g_se_loops.erase(std::remove(g_se_loops.begin(), g_se_loops.end(), handle), g_se_loops.end());
}

// The act's op-192 keys passed from `from` (exclusive) to `to` (inclusive), in HCTP frames: each played at (x, y, z).
// The core calls it for every fighter / prop whose act it advances (act ids as the mod's acts: 12600+n, 12700+n ...).
void ActSounds(uint8_t* base, uint32_t act, float from, float to, float x, float y, float z) {
  const auto it = g_actse.find(act);
  if (it == g_actse.end() || g_paused) return;
  // A room change is silent in HCTP: the press sets AnyNowLoad (CMoveStage 0x22ece8) and the sound op 192 does nothing
  // while it is 1 (SetAttr 0x1b4c34) [C]. Our door scene shows the leaf up close, which HCTP never does, so by default a
  // gate with a leaf (its exit act pushes one: SE 101) keeps its act's sounds; hctp.txt 'doorse=off' is HCTP's silence.
  // An open gateway, and everyone else meanwhile, stays silent either way.
  // (SYM's sounds have no such test, GameSE 0x1d5420: in its rooms all acts are heard during a room change, at a leaf or an open gateway.
  // These take none of the last kSpare of the 16 host players: song, beds and the weapons' blows share them)
  const bool scene = DoorSceneActive();
  const bool open = scene && std::none_of(it->second.begin(), it->second.end(), [](const auto& k) { return k[1] == 101; });
  if ((scene && !g_door_se) || (open && !Cur().game)) return;
  // (guard: the same key of the same act at the same spot plays at most once per kKeyAgain - a held act end whose
  // frame steps back each update read as a restart, and fired every key again each update: hctp-baseline
  // se21_room32_400 / 405, 106 x se81 in 3.6 s)
  static std::map<std::tuple<uint32_t, int, int, int, int>, std::chrono::steady_clock::time_point> last;
  constexpr auto kKeyAgain = std::chrono::milliseconds(400);
  const auto now = std::chrono::steady_clock::now();
  static int dropped = 0;
  int material = -1;  // (read at the first key due)
  for (const auto& k : it->second) {
    // (the double doors' shutting sound is keyed at frame 99, one past the switch at black: brought just before it)
    const float at = scene && k[1] == 102 ? std::min(float(k[0]), kShutBefore) : float(k[0]);
    if (!(at > from && at <= to)) continue;
    const auto id = std::make_tuple(act, k[0], k[1], int(std::floor(x / 8)), int(std::floor(z / 8)));
    if (const auto t = last.find(id); t != last.end() && now - t->second < kKeyAgain) {
      if (dropped++ % 50 == 0)
        REXLOG_INFO("hctp: se key again too soon: act {} frame {} se {} ({} dropped)", act, k[0], k[1], dropped);
      continue;
    }
    if (open) {
      constexpr int kPlayers = 16, kSpare = 6;
      const bool room_left = svr2011::HostSoundsActive() < kPlayers - kSpare;
      REXLOG_INFO("hctp: act {} frame {} asks for se {} in a room change with no leaf{}", act, k[0], k[1], room_left ? "" : ": left out, too many play");
      if (!room_left) continue;
    }
    last[id] = now;
    // (the key's own variant is not used, as in HCTP; backstage the ring mat's falls 11..16 are the hard floor's 33. A
    // variant the set has no sample of plays 0, as before: PlaySeAt)
    if (material < 0) material = Material(base, x, y, z);
    // (SYM, ChangeSE 0x1d5c00: only on a floor other than 0 are 11..16 the 33, and there 22 and 24 are SE 0, which no room has: silent)
    if (Cur().game && material && (k[1] == 22 || k[1] == 24) && !g_se.count({RoomNow(), k[1], material})) continue;
    const bool fall = k[1] >= 11 && k[1] <= 16 && (material || !Cur().game);
    PlaySeAt(base, RoomNow(), fall ? 33 : k[1], material, x, y, z, false, false);
  }
  if (last.size() > 4096) last.clear();
}

// Test aid SVR2011_AUDIO_LEVEL=1: the game's sound without and with the echo, as it goes out in stereo (the player's own fold and gain, before it
// stops it at full level = 1 and before the mute): the loudest place and how many places are over, every ~5 s a room has the echo. The songs
// are not in it, they go out beside it.
struct EchoLevel {
  float peak[2] = {}, most[2] = {};
  double sum[2] = {};
  int over[2] = {}, frames = 0;
  void Take(const uint8_t* frame, int which) {
    const auto fold = rex::audio::GetStereoFold();
    const float gain = rex::audio::GetOutputGain() * fold.scale;
    const auto at = [&](int c, int i) {
      uint32_t v;
      std::memcpy(&v, frame + 1024 * c + 4 * i, 4);
      return std::bit_cast<float>(__builtin_bswap32(v));
    };
    for (int i = 0; i < 256; ++i)
      for (int s = 0; s < 2; ++s) {
        const float x = std::fabs((at(s, i) + at(2, i) * fold.center + at(3, i) * fold.lfe + at(4 + s, i) * fold.surround) * gain);
        peak[which] = std::max(peak[which], x), over[which] += x > 1.0f, sum[which] += double(x) * x;
      }
    if (!which || ++frames < 940) return;
    for (int k = 0; k < 2; ++k) most[k] = std::max(most[k], peak[k]);
    REXLOG_INFO("hctp: echo level: without rms {:.5f} peak {:.3f} over {}, with rms {:.5f} peak {:.3f} over {}; highest so far {:.3f}, {:.3f}",
                std::sqrt(sum[0] / (940.0 * 512)), peak[0], over[0], std::sqrt(sum[1] / (940.0 * 512)), peak[1], over[1], most[0], most[1]);
    for (int k = 0; k < 2; ++k) peak[k] = 0, sum[k] = 0, over[k] = 0;
    frames = 0;
  }
};
// (its cost, once a run, over the first 2000 frames that have the echo, about 11 s: a frame lasts 5333 us)
void MixEcho(uint8_t* frame) {
  static int frames = 0;
  static double sum = 0, most = 0;
  if (frames >= 2000 || g_chip_depth.load(std::memory_order_relaxed) == 0.0f) return g_chip_echo.Frame(frame);
  const auto from = std::chrono::steady_clock::now();
  g_chip_echo.Frame(frame);
  const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - from).count();
  sum += us, most = std::max(most, us);
  if (++frames == 2000) REXLOG_INFO("hctp: echo on the game's own sounds: {:.1f} us a frame, the longest {:.0f}, of 5333", sum / frames, most);
}
void GameMix(uint8_t* frame) {
  static const bool levels = std::getenv("SVR2011_AUDIO_LEVEL") != nullptr;
  if (!levels || g_chip_depth.load(std::memory_order_relaxed) == 0.0f) return MixEcho(frame);
  static EchoLevel level;
  level.Take(frame, 0);
  MixEcho(frame);
  level.Take(frame, 1);
}

}  // namespace svr2011::hctp

namespace svr2011 {

// The game's own background sound of a backstage area (Play_Backstage_Ambient_Garage01, posted twice about a second
// before the match starts: hctp-baseline's build 26 logs) is not passed on in an HCTP room, which has its own bed.
// Called by the sound event hook (superstar_mods.cpp sub_82BEC030); true = answer with a playing id, post nothing.
// Every event the game posts comes through here: its pauses and its music's stop are noted for the room's audio.
bool HctpDropsSound(uint8_t* base, const char* event, uint32_t object) {
  hctp::AudioEvent(event);
  if (hctp::FloorDrops(base, event, object)) return true;
  if (std::strncmp(event, "Play_Backstage_Ambient_", 23) != 0 || !hctp::HctpRoomActive()) return false;
  REXLOG_INFO("hctp: the game's {:.60} is not passed on (the room has its own)", event);
  return true;
}

}  // namespace svr2011

// Every weapon sound of the game: a strike (from the hit), landings and the rest (its queue sub_821B13B0). Ours play
// HCTP's instead, and a weapon mod with sounds of its own has those (weapon_sounds.h).
REX_EXTERN(__imp__sub_825E69C0);
REX_HOOK_RAW(sub_825E69C0) {
  if (svr2011::hctp::WeaponSound(base, ctx.r3.u32) || svr2011::WeaponOwnSound(base, ctx.r3.u32)) return;
  __imp__sub_825E69C0(ctx, base);
}

// The game's finished mix, 256 samples of six channels, on its way to the PC's, phone's or console's output: sub_82D11398 lays it on its stack,
// asks this one for anything to put in its place, and hands it over.
REX_EXTERN(__imp__sub_82D11150);
REX_HOOK_RAW(sub_82D11150) {
  const uint32_t frame = uint32_t(ctx.lr) == 0x82D11460 ? ctx.r4.u32 : 0;
  __imp__sub_82D11150(ctx, base);
  if (frame) svr2011::WeaponSoundMix(base + frame);  // (first: a room echoes them as well)
  if (frame) svr2011::hctp::GameMix(base + frame);
}
