// WWE SmackDown vs. Raw 2011 - the player's own music in Story Designer's scenes (user, 24 Dec 2026, suggestion 138b03).
//
// The editor's SOUND screen (NONE / SONG / CHANT / REACTION / COMMENTARY) shows the sounds list, sas.pac SASE/DATA
// child 1 - 361 rows, 76 of them SONG: a superstar's id, his theme - at *(0x82EC4C88) + 328: rows of 8 bytes {u16 id,
// u16 DLC the row needs (FFFF none), u16 string id, u8 31, u8 section} at +4, how many at +12, the sections at +8 / +16.
// sub_826848C8 makes the screen's index of the rows (all rows without a DLC, in list order) each time it opens;
// sub_826844D8 shows each section's rows (by row +7); a pick saves the row's id, not its place (sub_82684308), in the
// moment's sound records at +3408 from its number: 8 records {u16 id, u8 page, 0}, FFFF none, 9999 stop. At each page
// start sub_82764570 hands the page's id to the scene's sound track (sub_82768058(sequence, 8, 1)). The music records
// at +3440 (list +416, child 2, sub_827646A8: track 1) are the same shape; this screen doesn't write them, a story
// file can.
//
// Here every song of the Music folder (music.h: the player's own and the superstar mods' themes) is a SONG row after
// the game's rows, numbered from 40000 - the number kept per PC beside the saves (Saves\.universe\story_music.txt, "<number>
// <tab> <song, relative to the Music folder>") so a story keeps its song when songs are added. When a page names
// one of ours the track gets 9999 (the game's music stops) and the song plays on a host voice at the game's music
// volume until another page names music or the scene ends. A number without its song here plays nothing.
//
// Sound effects (user, 29 Dec 2026): the files of the Sounds folder (beside the Music folder) are a section of their own
// after COMMENTARY, MY SOUNDS, numbered from 45000 (Saves\.universe\story_sounds.txt). The list's sections are data too:
// {u16 index, u16 string id} at +8, how many at +16, and the screen makes its pages from them. Such a sound plays once, at
// the game's sound effects volume, OVER whatever plays: the game's track isn't touched (sub_82768058 answers 0, the
// page's function then leaves), and neither is a song of ours. Another sound of ours, a stop (9999) on the same track or
// the scene's end ends it; so does its own end.
//
// Not on by itself: nothing changes until a player picks such a song. A story with one can't be uploaded to
// Community Creations (online.cpp). The game's own versions (2.3.0 and older) don't know these numbers. The song pauses
// with the game's sound (its Pause_ / Resume_ events, from superstar_mods.cpp's PostEvent hook, as media_mods.cpp does).
//
// Not on the Switch, nor with SVR2011_NV_LOCALS: there r30 is a local of the recompiled function, so the page's id can't
// be read or changed here (caller_nv.h) - the rows stay out too, so no story there names a song it would play as a
// theme. It needs a mid-function hook on r30 in switch/svr2011_codegen.toml first.

#include "story_music.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <string>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/memory.h>
#include <rex/ppc.h>

#include "generated/default/svr2011_init.h"
#include "caller_nv.h"
#include "music.h"

namespace fs = std::filesystem;

namespace {

constexpr uint32_t kMenu = 0x82EC4C88;       // -> Story Designer's data; +328 the sounds list
constexpr uint32_t kSoundList = 328;
constexpr uint8_t kSongSection = 1, kRowFlags = 31;  // (the game's SONG rows: section 1, flags 31)
constexpr uint32_t kSoundMgr = 0x82EC4C18;   // (the game's volumes: jukebox.cpp MusicVolume)
constexpr int kLimit = 500;                  // songs in the list at most
constexpr int kFirst = 40000, kLast = 44999;  // their numbers (a deleted song keeps its number, so more than the list shows)  // (the game's sounds use up to 20095 - 20000-20095 are its chants and reactions)
constexpr uint32_t kStrings = 0xD800;        // our rows' names: 16 bits (row +4); the game's ids end at 0xCF24, cutscene_mods' 0xD000-0xD50B
constexpr int kSoundFirst = 45000, kSoundLast = 49999;  // the player's sound effects
constexpr uint32_t kSoundStrings = 0xDA00;   // their names (0xDA00-0xDBF3)
constexpr uint32_t kSoundTitle = 0xDBFF;     // their section's: MY SOUNDS
constexpr uint32_t kRecords[] = {3408, 3440};  // a moment's sound and music records, from its number
constexpr uint32_t kFileMoments = 0x4E98, kMoment = 4056, kMoments = 500;
constexpr uint32_t kPageLr[] = {0x82764620, 0x8276475C};  // (sub_82764570's / sub_827646A8's call of sub_82768058: r30 the page's id)
constexpr uint16_t kStop = 9999;

rex::memory::Memory* g_memory = nullptr;
std::mutex g_mutex;
// Songs and sound effects: a folder's files, each with a number that stays.
struct Bank {
  const char* what;                        // for the log and the refused upload
  int first, last;
  uint32_t strings;
  std::vector<fs::path> (*files)();
  fs::path (*folder)();
  const char* prefix;                      // before the name in the list
  fs::path file;                           // the numbers
  std::map<int, std::string> names;        // number -> file (relative to the folder, generic form)
  std::map<std::string, int> numbers;
  std::vector<int> shown;                  // the list's own rows, in order: the number of each (its name: strings + place)
  bool full = false;
  size_t told = ~size_t(0);
};
Bank g_songs = {"music", kFirst, kLast, kStrings, svr2011::UserMusicSongs, svr2011::UserMusicFolder, "[MY MUSIC] "};
Bank g_sounds = {"sound", kSoundFirst, kSoundLast, kSoundStrings, svr2011::UserSounds, svr2011::UserSoundsFolder, ""};
Bank* const kBanks[] = {&g_songs, &g_sounds};
std::map<uint32_t, uint32_t> g_text;       // number (or kSoundTitle) -> guest text of its name
struct Table {
  uint32_t rows = 0, count = 0;            // the game's own
  uint32_t ours = 0, ours_count = 0;       // ours (a copy of the game's rows with the songs and sounds)
  uint32_t sections = 0, section_count = 0;  // the game's own
  uint32_t our_sections = 0;               // ours: one more
};
std::map<uint32_t, Table> g_tables;        // list address -> its rows
int g_handle = -1;                          // the song playing, -1 none
int g_playing = 0;
int g_effect = -1;                          // the sound effect playing, -1 none
int g_effect_id = 0, g_effect_track = 0;
int g_track = 0;                            // the track that started it: 0 the page's sounds (track 8), 1 its music (track 1)

std::string U8(const fs::path& p) {
  const auto u = p.generic_u8string();
  return std::string(reinterpret_cast<const char*>(u.data()), u.size());
}
uint32_t Be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
uint16_t Be16(const uint8_t* p) { return uint16_t(p[0] << 8 | p[1]); }
void Wr32(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 24), p[1] = uint8_t(v >> 16), p[2] = uint8_t(v >> 8), p[3] = uint8_t(v); }
void Wr16(uint8_t* p, uint16_t v) { p[0] = uint8_t(v >> 8), p[1] = uint8_t(v); }

void Save(const Bank& b) {
  if (b.file.empty()) return;
  std::error_code ec;
  fs::create_directories(b.file.parent_path(), ec);
  fs::path tmp = b.file;
  tmp += ".tmp";  // (not string(): letters outside the code page)
  {
    std::ofstream out(tmp, std::ios::binary);
    out << "# Story Designer: the number each " << (&b == &g_songs ? "song of the Music" : "sound of the Sounds")
        << " folder has in the stories here (made by the game)\n";
    for (const auto& [n, s] : b.names) out << n << '\t' << s << '\n';
    if (!out) return;
  }
  fs::rename(tmp, b.file, ec);
}

void Load(Bank& b) {
  std::ifstream in(b.file, std::ios::binary);
  std::string l;
  while (std::getline(in, l)) {
    if (!l.empty() && l.back() == '\r') l.pop_back();
    const size_t t = l.find('\t');
    if (l.empty() || l[0] == '#' || t == std::string::npos) continue;
    const int n = std::atoi(l.c_str());
    const std::string s = l.substr(t + 1);
    if (n < b.first || n > b.last || s.empty() || b.names.count(n) || b.numbers.count(s)) continue;
    b.names[n] = s, b.numbers[s] = n;
  }
}

// The folder's files with their numbers (new ones get the next free number), at most kLimit.
std::vector<int> Files(Bank& b) {
  std::vector<int> out;
  bool added = false;
  for (const fs::path& rel : b.files()) {
    const std::string s = U8(rel);
    if (s.empty()) continue;
    auto it = b.numbers.find(s);
    if (it == b.numbers.end()) {
      int n = b.first;
      while (n <= b.last && b.names.count(n)) ++n;
      if (n > b.last) {
        if (!b.full) REXLOG_WARN("[svr2011] story {}: no number left for {} (numbers {}-{} used)", b.what, s, b.first, b.last);
        b.full = true;
        continue;
      }
      b.names[n] = s, it = b.numbers.emplace(s, n).first, added = true;
    }
    out.push_back(it->second);
  }
  if (added) Save(b);
  return out;
}

uint32_t Text(const std::string& s) {
  const uint32_t at = g_memory ? g_memory->SystemHeapAlloc(uint32_t(s.size() + 1)) : 0;
  if (at) std::memcpy(g_memory->TranslateVirtual<char*>(at), s.c_str(), s.size() + 1);
  return at;
}

// A file's name in the list: without the extension, a song after [MY MUSIC] (a mod's theme: the mod's name).
std::string Name(const std::string& file) {
  std::string n = U8(fs::u8path(file).stem());
  if (n.empty()) n = file;
  std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return char(c >= 'a' && c <= 'z' ? c - 32 : c); });
  if (n.size() > 40) n.resize(40);
  return n;
}

// The game's volumes: 0 its music, 2 its sound effects (as media_mods.cpp).
float Volume(uint8_t* base, uint32_t index) {
  const uint32_t mgr = Be32(base + kSoundMgr);
  const uint32_t vols = mgr ? Be32(base + mgr + 36) : 0;
  if (!vols) return 1.0f;
  const uint32_t bits = Be32(base + vols + index * 4);
  float v;
  std::memcpy(&v, &bits, 4);
  return v >= 0.0f && v <= 1.0f ? v : 1.0f;
}

void StopLocked(const char* why = "the scene's end") {
  if (g_handle >= 0) {
    svr2011::HostSoundStop(g_handle);
    REXLOG_INFO("[svr2011] story music: stopped {} ({})", g_playing, why);
  }
  g_handle = -1, g_playing = 0;
}

void StopEffect(const char* why = "the scene's end") {
  if (g_effect >= 0) {
    const bool on = svr2011::HostSoundActive(g_effect);
    svr2011::HostSoundStop(g_effect);
    if (on) REXLOG_INFO("[svr2011] story sound: stopped {} ({})", g_effect_id, why);
  }
  g_effect = -1, g_effect_id = 0;
}

// The file of one of our numbers, empty if it isn't here (told in the log).
fs::path File(const Bank& b, int id) {
  const auto it = b.names.find(id);
  const fs::path file = it == b.names.end() ? fs::path() : b.folder() / fs::u8path(it->second);
  std::error_code ec;
  if (!file.empty() && fs::is_regular_file(file, ec)) return file;
  REXLOG_WARN("[svr2011] story {}: {} isn't here ({}) - the page has none", b.what, id, it == b.names.end() ? "unknown" : it->second);
  return {};
}

// The SOUND screen's list: the game's rows, ours among them (made again when a folder changed).
void FillList(uint8_t* base) {
  const uint32_t data = Be32(base + kMenu);
  if (!data || !g_memory) return;
  const uint32_t list = data + kSoundList;
  std::lock_guard lock(g_mutex);
  Table& t = g_tables[list];
  const uint32_t rows = Be32(base + list + 4), count = Be32(base + list + 12);
  const uint32_t sections = Be32(base + list + 8), section_count = Be32(base + list + 16);
  if (rows != t.ours || !t.ours) t.rows = rows, t.count = count;  // (a list read again: its own rows)
  if (sections != t.our_sections || !t.our_sections) t.sections = sections, t.section_count = section_count;
  if (!t.rows || t.count > 2000) return;
  uint32_t ours = 0;
  for (Bank* b : kBanks) {
    b->shown = Files(*b);
    if (b->shown.size() > size_t(kLimit)) {
      if (b->told != b->shown.size()) REXLOG_WARN("[svr2011] story {}: {} files - the first {} are in Story Designer's list", b->what, b->shown.size(), kLimit);
      b->told = b->shown.size();
      b->shown.resize(kLimit);
    }
    // (sounds only with a section to be in)
    if (b == &g_sounds && (!t.sections || !t.section_count || t.section_count > 32)) b->shown.clear();
    ours += uint32_t(b->shown.size());
  }
  const uint32_t n = t.count + ours;
  if (ours && (!t.ours || t.ours_count < n)) t.ours = g_memory->SystemHeapAlloc(n * 8 + 64, 0x10), t.ours_count = n;
  if (!g_sounds.shown.empty() && !t.our_sections) t.our_sections = g_memory->SystemHeapAlloc(33 * 4 + 64, 0x10);
  if (!g_sounds.shown.empty() && !t.our_sections) g_sounds.shown.clear();
  if (!ours || !t.ours) {
    for (Bank* b : kBanks) b->shown.clear();
    Wr32(base + list + 4, t.rows), Wr32(base + list + 12, t.count);
    Wr32(base + list + 8, t.sections), Wr32(base + list + 16, t.section_count);
    return;
  }
  // The songs right after the game's last SONG row, not at the list's end: the screen turns its cursor into a place in the
  // list by adding up the rows of the sections before it (sub_82688E40), so each section's rows must stay together, in the
  // sections' order. At the end, a pick of ours saved a chant, and every chant, reaction and comment was off by our number
  // of songs (test 2, 24 Dec). The sounds are the last section, so theirs are the last rows.
  uint32_t at = 0;
  for (uint32_t i = 0; i < t.count; ++i)
    if (base[t.rows + i * 8 + 7] == kSongSection) at = i + 1;
  if (!at) at = t.count;
  uint8_t* out = base + t.ours;
  const auto put = [&](const Bank& b, uint8_t section) {
    for (size_t i = 0; i < b.shown.size(); ++i, out += 8) {
      Wr16(out, uint16_t(b.shown[i])), Wr16(out + 2, 0xFFFF), Wr16(out + 4, uint16_t(b.strings + i));
      out[6] = kRowFlags, out[7] = section;
    }
  };
  std::memcpy(out, base + t.rows, at * 8), out += at * 8;
  put(g_songs, kSongSection);
  std::memcpy(out, base + t.rows + at * 8, (t.count - at) * 8), out += (t.count - at) * 8;
  put(g_sounds, uint8_t(t.section_count));
  Wr32(base + list + 4, t.ours), Wr32(base + list + 12, uint32_t(out - (base + t.ours)) / 8);
  if (g_sounds.shown.empty()) {
    Wr32(base + list + 8, t.sections), Wr32(base + list + 16, t.section_count);
  } else {
    std::memcpy(base + t.our_sections, base + t.sections, t.section_count * 4);
    Wr16(base + t.our_sections + t.section_count * 4, uint16_t(t.section_count));
    Wr16(base + t.our_sections + t.section_count * 4 + 2, uint16_t(kSoundTitle));
    Wr32(base + list + 8, t.our_sections), Wr32(base + list + 16, t.section_count + 1);
  }
  static size_t songs = ~size_t(0), sounds = ~size_t(0);
  if (songs != g_songs.shown.size() || sounds != g_sounds.shown.size())
    REXLOG_INFO("[svr2011] story music: {} of the player's songs and {} sounds in Story Designer's list with the game's {} rows, {} sections (limit {} each)",
                g_songs.shown.size(), g_sounds.shown.size(), t.count, Be32(base + list + 16), kLimit);
  songs = g_songs.shown.size(), sounds = g_sounds.shown.size();
}

}  // namespace

#if defined(__SWITCH__) || defined(SVR2011_NV_LOCALS)
// (r30 is a local of the calling function there: caller_nv.h hands it over before the call, and this puts the changed one back right after
// it - both entries in switch/svr2011_codegen.toml)
namespace {
thread_local bool t_stop_track = false;
}
void NxStoryTrack(PPCRegister& r30) {
  if (t_stop_track) r30.u64 = kStop, t_stop_track = false;
}
#endif

// sub_826848C8(screen): the SOUND screen makes its index of the list's rows.
REX_EXTERN(__imp__sub_826848C8);
REX_HOOK_RAW(sub_826848C8) {
  FillList(base);
  __imp__sub_826848C8(ctx, base);
}

// sub_82684308(screen): the SOUND screen saves the chosen row into the page's record (1) or can't (0: no story
// at 0x82EC4C90, or no free record). Logged, so a test can see a pick land.
REX_EXTERN(__imp__sub_82684308);
REX_HOOK_RAW(sub_82684308) {
  const uint32_t story = Be32(base + 0x82EC4C90);
  __imp__sub_82684308(ctx, base);
  REXLOG_INFO("[svr2011] story music: editor pick {} (story {:08X})", ctx.r3.u32 ? "saved" : "refused", story);
}

// sub_82768058(sequence, kind, index): a scene's track. From sub_82764570 (a page's sound) and sub_827646A8 (its
// music) r30 holds the page's id.
REX_EXTERN(__imp__sub_82768058);
REX_HOOK_RAW(sub_82768058) {
  const int track = uint32_t(ctx.lr) == kPageLr[0] ? 0 : uint32_t(ctx.lr) == kPageLr[1] ? 1 : -1;
  if (track >= 0) {
    const int id = int(SVR_CALLER_NV(ctx, r30) & 0xFFFF);
    const bool ours = id >= kFirst && id <= kLast;
    const bool effect = id >= kSoundFirst && id <= kSoundLast;
    std::lock_guard lock(g_mutex);
    const std::string why = "a page names " + std::to_string(id) + " on track " + (track ? "1" : "8");
    if (g_effect >= 0 && (effect || (id == kStop && track == g_effect_track))) StopEffect(why.c_str());
    if (effect) {
      const fs::path file = File(g_sounds, id);
      const float volume = Volume(base, 2);
      if (!file.empty() && (g_effect = svr2011::HostSoundStart(file, false, volume)) >= 0) {
        g_effect_id = id, g_effect_track = track;
        REXLOG_INFO("[svr2011] story sound: page plays {} ({}) at sound volume {:.2f}", id, g_sounds.names[id], volume);
      }
      ctx.r3.u64 = 0;  // (no track of the game's: what plays goes on under it)
      return;
    }
    if (g_handle >= 0 && (track == g_track || ours)) StopLocked(why.c_str());
    // (as on the game's tracks: what the same track names next ends it; one song of ours at a time)
    if (ours) {
#if defined(__SWITCH__) || defined(SVR2011_NV_LOCALS)
      t_stop_track = true;
#else
      ctx.r30.u64 = kStop;  // (the game's track stops; ours plays)
#endif
      const fs::path file = File(g_songs, id);
      const float volume = Volume(base, 0);
      if (!file.empty() && (g_handle = svr2011::HostSoundStart(file, true, volume)) >= 0) {
        g_playing = id, g_track = track;
        REXLOG_INFO("[svr2011] story music: page plays {} ({}) at music volume {:.2f}", id, g_songs.names[id], volume);
      }
    }
  }
  __imp__sub_82768058(ctx, base);
}

// sub_82764080(scene, flags): the scene's end (its destructor) - our song and sound with it.
REX_EXTERN(__imp__sub_82764080);
REX_HOOK_RAW(sub_82764080) {
  {
    std::lock_guard lock(g_mutex);
    StopLocked();
    StopEffect();
  }
  __imp__sub_82764080(ctx, base);
}

namespace svr2011 {

void StoryMusicEvent(const char* e) {
  if (!e || (g_handle < 0 && g_effect < 0)) return;  // (a quick look: the game posts many events)
  const bool pause = !std::strcmp(e, "Pause_start") || !std::strcmp(e, "Pause_ALL_Audio");
  const bool resume = !std::strcmp(e, "Pause_Resume") || !std::strcmp(e, "Resume_ALL_Audio");
  const bool stop = !std::strcmp(e, "Stop_ALL_Audio") || !std::strcmp(e, "Stop_All_Audio");
  if (!pause && !resume && !stop) return;
  std::lock_guard lock(g_mutex);
  if (stop) {
    StopLocked(e), StopEffect(e);
    return;
  }
  if (g_handle >= 0) HostSoundPause(g_handle, pause);
  if (g_effect >= 0) HostSoundPause(g_effect, pause);
  if (g_handle >= 0 || g_effect >= 0) REXLOG_INFO("[svr2011] story music: {} ({})", pause ? "paused" : "resumed", e);
}

}  // namespace svr2011

namespace svr2011 {

void InstallStoryMusic(rex::memory::Memory* memory, const fs::path& saves) {
  std::lock_guard lock(g_mutex);
  g_memory = memory;
  for (Bank* b : kBanks) {
    b->file = saves.empty() ? fs::path() : saves / ".universe" / (b == &g_songs ? "story_music.txt" : "story_sounds.txt");
    b->names.clear(), b->numbers.clear();
    Load(*b);
    Files(*b);  // (numbers for new files now: a story plays them before the editor's list was opened)
  }
}

uint32_t StoryMusicString(uint32_t id) {
  if (id < kStrings || id > kSoundTitle) return 0;
  std::lock_guard lock(g_mutex);
  if (id == kSoundTitle) return g_text.count(id) ? g_text[id] : g_text[id] = Text("MY SOUNDS");
  const Bank& b = id < kSoundStrings ? g_songs : g_sounds;
  if (id - b.strings >= b.shown.size()) return 0;
  const int number = b.shown[id - b.strings];
  const auto s = b.names.find(number);
  if (s == b.names.end()) return 0;
  if (const auto it = g_text.find(uint32_t(number)); it != g_text.end()) return it->second;  // (by number: a place gets another song when songs change)
  return g_text[uint32_t(number)] = Text(b.prefix + Name(s->second));
}

std::vector<std::string> StoryOwnMusic(const uint8_t* story, size_t size) {
  std::vector<std::string> out;
  std::lock_guard lock(g_mutex);
  for (uint32_t i = 0; i < kMoments; ++i) {
    const size_t p = kFileMoments + size_t(i) * kMoment;
    if (p + kMoment > size) break;
    if (Be16(story + p - 6) == 0xFFFF || story[p - 8] != 1) continue;
    for (uint32_t k = 0; k < 16; ++k) {
      const int id = Be16(story + p + kRecords[k / 8] + 4 * (k % 8));
      if (id < kFirst || id > kSoundLast) continue;
      const Bank& b = id < kSoundFirst ? g_songs : g_sounds;
      const auto s = b.names.find(id);
      const std::string what = std::string(b.what) + " " + (s == b.names.end() ? std::to_string(id) : Name(s->second));
      if (std::find(out.begin(), out.end(), what) == out.end()) out.push_back(what);
    }
  }
  return out;
}

}  // namespace svr2011
