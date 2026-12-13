// WWE SmackDown vs. Raw 2011 - online: another player's mod entrance theme and movie (suggestion 3a7e5a).
//
// Online, each game builds every player's superstar record for the match (sub_824F6AE0: a 1724-byte copy, the
// entrance at +0x2C4) and sub_824F6748(?, record, owner) clears what can't play on this console when the owner
// isn't this console's player (sub_824CC568): a USER PLAYLIST theme (music 254) becomes 255 - Play_MUS_0255, no
// music - and a highlight reel movie (1000-1019) the superstar's own (+0x2C4 + 6). A user movie (700-899, the
// port's) passed through with the other PC's id - each PC numbers its own (user_movies.cpp), so it showed another
// movie or none. A mod superstar's theme and movie are exactly those (superstar_mods.cpp SetEntranceMedia): the
// other player's side played silent, its movie blank or wrong (LAN 13 Dec: each game played only its own player's
// theme).
//
// Now, for another player's record: its theme's playlist name or its movie id is looked up in the lobby tables'
// entrance media (online_mods.h - by mod key, with the files' hashes). The same mod here with the same theme file:
// its USER PLAYLIST name HERE goes into the record (a name can differ: "<name> [<folder>]") and 254 stays; the same
// movie file: this PC's movie id. Anything else is the game's own: no theme (255), and a user movie id that isn't
// this mod's here gives way to the superstar's own movie (never another PC's id, which is some other movie here).
// Presentation only: the music and movie a console plays (the entrance's length and sync points are the game's -
// online_cpu.cpp waits for every console at each entrance's start); no file is sent.
// Test aid: SVR2011_TEST_ENTRANCE_MEDIA_OFF=1 - the game's own (the control runs).
#include <cstdint>
#include <cstdlib>
#include <string>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>

#include "generated/default/svr2011_init.h"
#include "online_mods.h"
#include "p2p.h"

namespace {

constexpr uint32_t kEntrance = 0x2C4, kMusic = 0x10, kMovie = 0x12, kOwnMovie = 0x06, kSongName = 0xCC, kSongChars = 40;
constexpr uint16_t kUserPlaylist = 254, kNoMusic = 255;
constexpr int kFirstUserMovie = 700, kLastUserMovie = 899;

uint16_t Rd16(const uint8_t* p) { return uint16_t(p[0] << 8 | p[1]); }
void Wr16(uint8_t* p, uint16_t v) { p[0] = uint8_t(v >> 8), p[1] = uint8_t(v); }

// The entrance's USER PLAYLIST name (UTF-16BE, 40 characters with the terminator; the port's names are 8-bit).
std::string SongOf(const uint8_t* e) {
  std::string s;
  for (uint32_t i = 0; i < kSongChars; ++i) {
    const uint16_t c = Rd16(e + kSongName + 2 * i);
    if (!c) break;
    s += c < 0x100 ? char(c) : '?';
  }
  return s;
}
void SetSong(uint8_t* e, const std::string& name) {
  for (uint32_t i = 0; i < kSongChars; ++i) Wr16(e + kSongName + 2 * i, i < name.size() && i < kSongChars - 1 ? uint8_t(name[i]) : 0);
}

bool Off() {
  static const bool off = std::getenv("SVR2011_TEST_ENTRANCE_MEDIA_OFF") != nullptr;
  return off;
}

}  // namespace

REX_EXTERN(__imp__sub_824F6748);
REX_HOOK_RAW(sub_824F6748) {
  const uint32_t record = ctx.r4.u32, owner = ctx.r5.u32;
  if (!record || Off() || !svr2011::P2POnlineMode()) {
    __imp__sub_824F6748(ctx, base);
    return;
  }
  PPCContext c = ctx;
  sub_824CC568(c, base);  // (this console's player, as the function itself asks)
  const bool other = c.r3.u32 != owner;
  uint8_t* e = base + record + kEntrance;
  const uint16_t music = Rd16(e + kMusic);
  const int movie = Rd16(e + kMovie);
  const std::string song = music == kUserPlaylist ? SongOf(e) : std::string();
  __imp__sub_824F6748(ctx, base);
  if (!other) return;
  svr2011::OnlineModMedia m;
  bool found = !song.empty() && svr2011::OnlineModMediaBySong(song, &m);
  if (!found && movie >= kFirstUserMovie && movie <= kLastUserMovie) found = svr2011::OnlineModMediaByMovie(movie, &m);
  std::string said;
  if (!song.empty()) {
    if (found && m.song_same) {
      Wr16(e + kMusic, kUserPlaylist);
      SetSong(e, m.song);
      said += " theme \"" + song + "\" -> \"" + m.song + "\"";
    } else {
      said += " theme \"" + song + "\" not here (" + (found ? "another file" : "no such mod") + "): none";
    }
  }
  if (movie >= kFirstUserMovie && movie <= kLastUserMovie) {
    if (found && m.movie_same) {
      Wr16(e + kMovie, uint16_t(m.movie));
      said += " movie " + std::to_string(movie) + " -> " + std::to_string(m.movie);
    } else {
      Wr16(e + kMovie, Rd16(e + kOwnMovie));  // (the superstar's own, as the game does for a highlight reel)
      said += " movie " + std::to_string(movie) + " not here (" + (found ? "another file" : "no such mod") + "): its own " +
              std::to_string(Rd16(e + kOwnMovie));
    }
  }
  if (!said.empty())
    REXLOG_INFO("online: another player's entrance{}{}", found ? " (" + m.label + ")" : "", said);
}
