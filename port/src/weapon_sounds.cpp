// WWE SmackDown vs. Raw 2011 - a weapon mod's own sounds (see weapon_sounds.h).
#include "weapon_sounds.h"

#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <fmt/format.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>

#include "generated/default/svr2011_init.h"
#include "music.h"
#include "weapon_mods.h"
#include "weapon_sound_file.h"

namespace svr2011 {
namespace {

namespace fs = std::filesystem;
namespace ws = weapon_sound;
using Clock = std::chrono::steady_clock;

uint32_t Rd32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
uint32_t Rd16(const uint8_t* p) { return uint32_t(p[0]) << 8 | p[1]; }
float RdF(const uint8_t* p) { return std::bit_cast<float>(Rd32(p)); }

constexpr uint32_t kSoundMgr = 0x82EC4C18;       // (-> +36: the volumes: music, -, effects, voice)
constexpr uint32_t kWeaponObjects = 0x82DE0220;  // (72)
constexpr uint32_t kFrames = 0x82E3CD0C;
constexpr const char* kWhat[kWeaponSounds] = {"hit", "drop", "break"};
constexpr uint32_t kNumberAt[kWeaponSounds] = {16, 18, 20};  // (in the settings' entry)
// A file at full level comes in 7 dB down, as a superstar mod's name call does (the game's own calls lie there).
constexpr float kLevel = 0.447f;

struct Sound {
  std::string name;
  std::vector<int16_t> pcm;
};
using SoundPtr = std::shared_ptr<const Sound>;
struct Own {
  std::string stamp;                           // the files as they were when read
  bool asked = false;                          // (on its way, or here)
  std::array<std::vector<SoundPtr>, kWeaponSounds> of;
  std::array<size_t, kWeaponSounds> turn{};
};
struct Job {
  std::string path, folder, stamp;
  std::array<std::string, kWeaponSounds> names;
};
// (never destroyed: the reading thread waits on them for as long as the game runs, also as it closes)
std::mutex& g_mutex = *new std::mutex;  // (everything here but the mix's voices)
std::condition_variable& g_wake = *new std::condition_variable;
std::map<std::string, Own>& g_own = *new std::map<std::string, Own>;  // (by the mod's folder)
std::deque<Job>& g_jobs = *new std::deque<Job>;
bool g_thread = false;
std::map<std::pair<uint32_t, int>, Clock::time_point> g_last;  // (weapon object, event)
struct Flew {
  uint32_t weapon = 0, id = 0, number = 0, frame = 0;
} g_flew;

fs::path PathOf(const std::string& folder, const std::string& name) { return fs::path(folder) / fs::path(std::u8string(name.begin(), name.end())); }

std::string StampOf(const WeaponMod& m) {
  std::string s;
  std::error_code ec;
  for (const std::string& names : m.own_sounds)
    for (const std::string& n : ws::Names(names)) {
      if (ws::BadName(n)) continue;
      const fs::path f = fs::path(m.path) / fs::path(std::u8string(n.begin(), n.end()));
      const auto size = fs::file_size(f, ec);
      s += fmt::format("{}|{}|", n, ec ? 0 : uint64_t(size));
      const auto t = fs::last_write_time(f, ec);
      s += fmt::format("{};", ec ? 0 : int64_t(t.time_since_epoch().count()));
    }
  return s;
}

SoundPtr Read(const Job& job, const std::string& name, double* seconds, std::string* why) {
  if (const char* bad = ws::BadName(name)) return *why = bad, nullptr;
  const fs::path file = PathOf(job.path, name);
  std::error_code ec;
  // (a link could lead out of the folder)
  if (fs::is_symlink(fs::symlink_status(file, ec)) || !fs::is_regular_file(file, ec)) return *why = "it isn't in the mod's folder", nullptr;
  if (const auto size = fs::file_size(file, ec); ec || size > ws::kMostBytes)
    return *why = fmt::format("it is bigger than {} MB", ws::kMostBytes >> 20), nullptr;
  std::vector<float> mono;
  int rate = 0;
  if (ws::Lower(name).ends_with(".wav")) {
    std::ifstream in(file, std::ios::binary);
    if (const char* bad = in ? ws::ReadWav(in, &mono, &rate) : "it can't be read") return *why = bad, nullptr;
  } else if (!DecodeSound(file, ws::kMostSeconds + 0.5, &mono, &rate)) {
    return *why = "it can't be decoded here", nullptr;
  }
  if (mono.empty() || rate <= 0) return *why = "it is empty", nullptr;
  const double length = double(mono.size()) / rate;
  if (length > ws::kMostSeconds + 0.1) return *why = fmt::format("it is longer than {:.0f} s", ws::kMostSeconds), nullptr;
  if (*seconds + length > ws::kMostSecondsMod) return *why = fmt::format("the mod's sounds are over {:.0f} s together", ws::kMostSecondsMod), nullptr;
  *seconds += length;
  auto s = std::make_shared<Sound>();
  s->name = name, s->pcm = ws::AtMixRate(mono, rate);
  return s;
}

void Reader() {
  for (;;) {
    Job job;
    {
      std::unique_lock lock(g_mutex);
      g_wake.wait(lock, [] { return !g_jobs.empty(); });
      job = std::move(g_jobs.front()), g_jobs.pop_front();
    }
    std::array<std::vector<SoundPtr>, kWeaponSounds> of;
    std::map<std::string, SoundPtr> read;  // (one file for two events: once)
    double seconds = 0;
    std::string said;
    for (int what = 0; what < kWeaponSounds; ++what) {
      const auto names = ws::Names(job.names[size_t(what)]);
      for (size_t i = 0; i < names.size(); ++i) {
        std::string why;
        SoundPtr s;
        if (i >= ws::kMostFiles) why = fmt::format("an event has {} at most", ws::kMostFiles);
        else if (const auto it = read.find(names[i]); it != read.end()) s = it->second;
        else s = Read(job, names[i], &seconds, &why);
        if (s) of[size_t(what)].push_back(s), read[names[i]] = s;
        else REXLOG_WARN("[svr2011] weapon sounds: {} - sound_{}={} is left out: {}", job.folder, kWhat[what], names[i], why);
      }
      said += fmt::format("{}{} {}", what ? ", " : "", kWhat[what], of[size_t(what)].empty() ? std::string("borrowed") : std::to_string(of[size_t(what)].size()));
    }
    {
      std::lock_guard lock(g_mutex);
      if (Own& o = g_own[job.path]; o.stamp == job.stamp) o.of = std::move(of), o.turn = {};
    }
    REXLOG_INFO("[svr2011] weapon sounds: {}: {} ({:.1f} s in memory)", job.folder, said, seconds);
  }
}

// The mod's next file for this event; null: none (the borrowed sound then).
SoundPtr Next(const WeaponMod* m, int what, bool take) {
  if (!m || m->own_sounds[size_t(what)].empty()) return nullptr;
  std::lock_guard lock(g_mutex);
  const auto it = g_own.find(m->path);
  if (it == g_own.end() || it->second.of[size_t(what)].empty()) return nullptr;
  const auto& files = it->second.of[size_t(what)];
  size_t& turn = it->second.turn[size_t(what)];
  const SoundPtr s = files[turn % files.size()];
  if (take) turn = (turn + 1) % files.size();
  return s;
}

// -- the mix ------------------------------------------------------------------------------------------------------------------------------------

struct Voice {
  SoundPtr sound;
  size_t at = 0;
  float gain = 0, peak = 0;
};
constexpr size_t kVoices = 8;
std::mutex g_mix_mutex;
std::vector<Voice> g_voices;
std::vector<SoundPtr> g_over;  // (let go by the next blow, not by the sound's thread)
std::atomic<bool> g_any{false};
std::atomic<float> g_ear[3]{};
std::atomic<bool> g_ear_set{false};

float Effects(const uint8_t* base) {
  const uint32_t mgr = Rd32(base + kSoundMgr), vols = mgr ? Rd32(base + mgr + 36) : 0;
  const float v = vols ? RdF(base + vols + 8) : 1.0f;
  return v >= 0.0f && v <= 1.0f ? v : 1.0f;
}

void Play(const uint8_t* base, uint32_t weapon, const WeaponMod& m, int what, float loud) {
  // (the named and the numbered sound of one blow, or two touches of one landing: once)
  const auto now = Clock::now();
  const auto again = std::chrono::milliseconds(what == kWeaponBreak ? 500 : 120);
  {
    std::lock_guard lock(g_mutex);
    const auto [it, fresh] = g_last.try_emplace({weapon, what}, now);
    if (!fresh && now - it->second < again) return;
    it->second = now;
    if (g_last.size() > 256) std::erase_if(g_last, [&](const auto& l) { return now - l.second > std::chrono::seconds(2); });
  }
  const SoundPtr s = Next(&m, what, true);
  if (!s) return;
  const uint32_t body = Rd32(base + weapon + 304);
  const uint32_t at = body ? body : weapon + 288;
  const float x = RdF(base + at), y = RdF(base + at + 4), z = RdF(base + at + 8);
  float d = 0;
  if (g_ear_set && std::isfinite(x) && std::isfinite(z)) d = std::hypot(x - g_ear[0], z - g_ear[2]);
  const float gain = kLevel * Effects(base) * loud * ws::Carries(d);
  size_t playing = 0;
  if (gain > 0.0f) {
    std::lock_guard lock(g_mix_mutex);
    g_over.clear();
    g_over.reserve(2 * kVoices), g_voices.reserve(kVoices);
    if (g_voices.size() >= kVoices) g_voices.erase(g_voices.begin());  // (the oldest)
    g_voices.push_back({s, 0, gain, 0});
    playing = g_voices.size();
    g_any = true;
  }
  REXLOG_INFO("[svr2011] weapon sounds: {} {}: {} at ({:.0f} {:.0f} {:.0f}) d {:.0f} vol {:.3f} ({} playing, frame {})", m.folder, kWhat[what], s->name,
              x, y, z, d, gain, playing, Rd32(base + kFrames));
}

// -- which of the game's sounds ours stand for ----------------------------------------------------------------------------------------------------

struct Scope {  // the weapon whose number may be posted in the call that is running, and that number
  uint32_t weapon = 0, number = 0;
  int what = 0;
  float loud = 1.0f;
};
thread_local Scope t_number;     // (sub_825E8E40, a sound by number)
thread_local uint32_t t_muted = 0;  // (sub_82BEC030, by name)

const WeaponMod* ModOfObject(const uint8_t* base, uint32_t weapon, int what) {
  const WeaponMod* m = weapon ? OwnSoundWeapon(Rd32(base + weapon + 80)) : nullptr;
  return Next(m, what, false) ? m : nullptr;
}
uint32_t NumberOf(const uint8_t* base, uint32_t weapon, int what) { return WeaponSoundNumber(base, Rd32(base + weapon + 80), kNumberAt[what]); }

Scope ScopeFor(const uint8_t* base, uint32_t weapon, int what) {
  if (!ModOfObject(base, weapon, what)) return {};
  return {weapon, NumberOf(base, weapon, what), what, 1.0f};
}

}  // namespace

void WeaponSoundsWanted(const WeaponMod& m) {
  bool any = false;
  for (const std::string& s : m.own_sounds) any = any || !s.empty();
  if (!any || m.hctp) return;
  const std::string stamp = StampOf(m);
  std::lock_guard lock(g_mutex);
  Own& o = g_own[m.path];
  if (o.asked && o.stamp == stamp) return;
  o.asked = true, o.stamp = stamp;
  for (auto& of : o.of) of.clear();
  g_jobs.push_back({m.path, m.folder, stamp, m.own_sounds});
  if (!std::exchange(g_thread, true)) std::thread(Reader).detach();
  g_wake.notify_one();
}

bool WeaponOwnSound(uint8_t* base, uint32_t event) {
  if (!event) return false;
  const uint32_t weapon = Rd32(base + event + 12);
  if (!weapon) return false;
  const WeaponMod* m = OwnSoundWeapon(Rd32(base + event + 8));
  if (!m) return false;
  int what = -1;
  float loud = 1.0f;
  switch (Rd32(base + event)) {
    case 0x1873B: what = kWeaponHit; break;
    case 0x1873C: what = kWeaponHit, loud = 0.7f; break;
    case 0x18739: what = kWeaponBreak; break;
    case 0x18749: what = kWeaponDrop; break;
    case 0x1874D: {  // (how hard it lands: the game has three sounds for it)
      const float force = RdF(base + event + 64);
      what = kWeaponDrop, loud = force > 7.0f ? 1.0f : force > 1.5f ? 0.6f : 0.3f;
      break;
    }
    default: return false;
  }
  if (!Next(m, what, false)) return false;
  Play(base, weapon, *m, what, loud);
  return true;
}

void WeaponSoundFlew(uint8_t* base, uint32_t weapon) {
  if (!ModOfObject(base, weapon, kWeaponHit)) return;
  std::lock_guard lock(g_mutex);
  g_flew = {weapon, Rd32(base + weapon + 80), NumberOf(base, weapon, kWeaponHit), Rd32(base + kFrames)};
}

bool WeaponSoundMuted(const char* event) {
  if (!t_muted) return false;
  // ("Play_<name>_2031_0_0": the number between two marks)
  char n[16];
  std::snprintf(n, sizeof(n), "_%04u", t_muted);
  const char* at = std::strstr(event, n);
  return at && (at[5] == '_' || !at[5]);
}

void WeaponSoundEar(float x, float y, float z) { g_ear[0] = x, g_ear[1] = y, g_ear[2] = z, g_ear_set = true; }

void WeaponSoundMix(uint8_t* frame) {
  if (!g_any.load(std::memory_order_relaxed)) return;
  static const bool levels = std::getenv("SVR2011_TEST_SOUND_LEVELS") != nullptr;
  std::lock_guard lock(g_mix_mutex);
  for (Voice& v : g_voices) {
    const size_t n = std::min<size_t>(256, v.sound->pcm.size() - v.at);
    ws::MixInto(frame, v.sound->pcm.data() + v.at, n, v.gain, &v.peak);
    v.at += n;
    if (v.at < v.sound->pcm.size()) continue;
    if (levels) REXLOG_INFO("[svr2011] weapon sounds: {} mixed to its end, {:.2f} s, peak {:.3f}", v.sound->name, double(v.at) / ws::kRate, v.peak);
    if (g_over.size() < g_over.capacity()) g_over.push_back(std::move(v.sound));
    v.sound = nullptr;
  }
  std::erase_if(g_voices, [](const Voice& v) { return !v.sound; });
  g_any = !g_voices.empty();
}

}  // namespace svr2011

// A sound by its number (r3 whose, r4 the number). In the two calls below it may be a weapon's own: ours then, and nothing posted.
REX_EXTERN(__imp__sub_825E8E40);
REX_HOOK_RAW(sub_825E8E40) {
  using namespace svr2011;
  if (const Scope s = t_number; s.weapon && s.number && ctx.r4.u32 == s.number) {
    if (const WeaponMod* m = OwnSoundWeapon(Rd32(base + s.weapon + 80))) {
      Play(base, s.weapon, *m, s.what, s.loud);
      return;
    }
  }
  __imp__sub_825E8E40(ctx, base);
}

// A weapon has had its hits (r3 the part of it that counts them, +48 the weapon): it breaks, number +20.
REX_EXTERN(__imp__sub_82282440);
REX_HOOK_RAW(sub_82282440) {
  using namespace svr2011;
  const Scope was = std::exchange(t_number, ScopeFor(base, Rd32(base + ctx.r3.u32 + 48), kWeaponBreak));
  __imp__sub_82282440(ctx, base);
  t_number = was;
}

// A weapon's act ends (r3 the weapon): 15170 is the landing from a throw, number +18.
REX_EXTERN(__imp__sub_821D0A68);
REX_HOOK_RAW(sub_821D0A68) {
  using namespace svr2011;
  const Scope was = std::exchange(t_number, ScopeFor(base, ctx.r3.u32, kWeaponDrop));
  __imp__sub_821D0A68(ctx, base);
  t_number = was;
}

// The sound of a blow (r3 a man's sounds, +2192 the man): the number at his +2196 (>> 2; with 0x2000 a weapon's +16, set by sub_82283988: his who
// holds it, or the man's a loose one hit), then the strike by name of the weapon in his hand.
REX_EXTERN(__imp__sub_825F8A18);
REX_HOOK_RAW(sub_825F8A18) {
  using namespace svr2011;
  const uint32_t was = t_muted;
  t_muted = 0;
  const uint32_t man = ctx.r3.u32 ? Rd32(base + ctx.r3.u32 + 2192) : 0, blow = man ? Rd16(base + man + 2196) >> 2 : 0;
  if (blow & 0x2000) {
    const uint32_t number = blow & 0x1FFF, slot = Rd32(base + man + 1828);
    const uint32_t held = slot < 72 ? Rd32(base + kWeaponObjects + 4 * slot) : 0;
    Flew flew;
    {
      std::lock_guard lock(g_mutex);
      if (g_flew.weapon && g_flew.number == number && Rd32(base + kFrames) - g_flew.frame <= 60) flew = std::exchange(g_flew, {});
    }
    if (held && ModOfObject(base, held, kWeaponHit) && NumberOf(base, held, kWeaponHit) == number) {
      t_muted = number;  // (its strike by name comes at the end of this call)
    } else if (flew.weapon && Rd32(base + flew.weapon + 80) == flew.id) {
      if (const WeaponMod* m = ModOfObject(base, flew.weapon, kWeaponHit)) {
        t_muted = number;
        Play(base, flew.weapon, *m, kWeaponHit, 1.0f);
      }
    }
  }
  __imp__sub_825F8A18(ctx, base);
  t_muted = was;
}
