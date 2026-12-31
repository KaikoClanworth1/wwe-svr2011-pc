// Superstar mods (arenas branch): up to 137 new playable characters from
// <game>/Mods/Superstars/<id>/ (manifest.txt: name=, short=, base=<character
// id>, song=, movie=; ch.pac: a character model pac; a "disabled" file turns
// one off). docs/SUPERSTAR_MODS.md has the whole story.
//
// The game's character database (from re_roster): ids 50..69 are the 20 DLC
// slots (real DLC uses 51..58) and many disc ids hold blank placeholder
// records; each has a record, profile and save room but nobody in it. A
// superstar mod takes one of those ids (kPool, kept in slots.txt):
// - files: the model pac's EMD entries are named "%06d%02d" (id, attire*10 +
//   kind); a copy with the slot's id in the names, and a pack of select
//   screen renders (SSFA/SSFB/SSFC "%04d" = attire*1000 + id) copied from
//   the base character's in DLC_HD.pac, both in Mods/SuperstarOverlay and
//   mounted with the game's own pac mount (sub_826A1780(path, 0)) once its
//   file system is up (end of sub_825953B0 / sub_82595428);
// - records: the base character's 260-byte roster record (0x82E407C0 +
//   index * 260, index from the u16 table at 0x82DB3610) and 1056-byte
//   profile (0x82E7C920 + index * 1056) copied to the slot, with the mod's
//   names, selectable (+221) and DLC (+257) set and its own id as "same
//   person" (+228); again after the loaders (sub_82B89E50, sub_82594C78), a
//   save load (sub_8257A218) and before every roster list is built
//   (sub_82736C68), since saves carry the records;
// - owned: DLC-flagged ids must be owned (sub_828C1288 / sub_82589198):
//   mods are.
// The select screen shows them in the EXTRA list (managers.cpp, the M tile).
#include "caller_nv.h"
#include "big_roster.h"
#include "cam_mod_moves.h"
#include "cae_mod_motions.h"
#include "mod_folder.h"
#include "hctp/slobber_anywhere.h"
#include "no_mods.h"
#include "caw_limits.h"
#include "blood.h"
#include "mem_trace.h"
#include "ring_rules.h"
#include "superstar_mods.h"
#include "title_new.h"
#include "mod_transfer.h"
#include "p2p.h"
#include "match_box.h"
#include "superstar_threads.h"
#include "recomp_launcher.h"
#include "stock_looks.h"
#include "story_mods.h"
#include "extra_universe.h"
#include "universe_edit.h"
#include "universe_log.h"
#include "universe_mods.h"
#include "universe_welcome.h"
#include "move_packs.h"
#include "backstage_access.h"
#include "weapon_motions.h"
#include "weapon_sounds.h"
#include "weapon_mods.h"
#include "arena_mods.h"
#include "backstage_normal.h"
#include "startup_pump.h"
#include "frame_rate.h"
#include "cae_attire.h"
#include "match_types.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include <rex/filesystem.h>
#include <rex/filesystem/devices/host_path_device.h>
#include <rex/filesystem/vfs.h>
#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/system/xmemory.h>
#include <rex/thread.h>

#include "generated/default/svr2011_init.h"
#include "../modmaker/svrfmt/pac.h"
#include "../modmaker/svrfmt/texture.h"
#include "../modmaker/svrfmt/staff_limits.h"
#include "crowd_signs.h"
#include "jukebox.h"
#include "media_mods.h"
#include "vs_styles.h"
#include "caw_parts.h"
#include "cutscene_mods.h"
#include "match_sounds.h"
#include "story_music.h"
#include "music.h"
#include "hd_movies.h"
#include "user_movies.h"
#include "weapon_grips.h"
#include "ascii_fold.h"  // (launcher/)
#include "../modmaker/svrfmt/bytes.h"
#include "util.h"

namespace fs = std::filesystem;

REXCVAR_DEFINE_BOOL(per_mod_saves, false, "Gameplay",
                    "Experimental: each superstar mod's save data (record, moves, entrance) in Saves/.mods/<mod>.dat instead "
                    "of SaveData.dat - an uninstalled mod leaves the save clean, a reinstalled one gets its data back");

namespace {

// The ids mods take (137): disc ids whose roster record is a blank placeholder
// ("0", loaded from CHAR/DAT, not selectable) with no model, select render,
// entrance or match data anywhere in the game's pacs (61 of them; the same
// DAT / PRO entries in the disc's and the DLCs' chEtc), then the free DLC
// slots (59-69; real DLC uses 51-58). Each has a record, profile and save
// slot (the game indexes 242 ids, 0-321). (Disc ids first: a DLC slot's
// placeholder profile changes with the DLC mounted - IsBlank / RecordBlanks.)
// The 22 after 227 were added later (50 -> 72 slots); a mod keeps its id (slots.txt).
// Then 65 ids the game indexes but keeps "absent" (present flag 0x82DB3AE0 +
// id off, read only by sub_828B7078: the CHAR/DAT and CHAR/PRO loaders skip
// them, the roster getters give none): the same blank "0" placeholder records
// and profiles as the others, no model, render or titantron (108 and 109 have
// a model pac left: not used). A mod on one is made present (the hook on
// sub_828B7078 below); unused ones stay absent. 72 -> 137, the new ids after
// the old so existing mods and saves keep theirs.
constexpr uint32_t kPool[] = {111, 114, 121, 127, 128, 129, 130, 136, 141, 148, 149, 151, 152,
                              154, 155, 157, 162, 163, 167, 168, 172, 173, 181, 185, 189, 200,
                              202, 203, 204, 206, 207, 209, 213, 214, 220, 221, 223, 225, 227,
                              228, 229, 230, 232, 233, 246, 247, 252, 258, 260, 266, 269, 270,
                              273, 280, 285, 286, 302, 303, 304, 307, 320,
                              59,  60,  61,  62,  63,  64,  65,  66,  67,  68,  69,
                              113, 116, 119, 120, 124, 133, 134, 138, 140, 142, 144, 146, 156,
                              159, 170, 171, 180, 183, 184, 193, 194, 196, 197, 198, 199, 210,
                              211, 212, 215, 216, 217, 222, 226, 235, 236, 237, 238, 239, 240,
                              241, 242, 243, 244, 245, 248, 249, 250, 253, 254, 259, 264, 298,
                              300, 308, 309, 310, 311, 312, 313, 314, 315, 316, 317, 318, 319};
static_assert(std::size(kPool) == 137);
constexpr uint32_t kOwnId = 32, kOwnId2 = 218;  // u16 own id in the record
constexpr uint32_t kSignIds = 210;               // u16[4]: the crowd signs its fans hold (id*10 + 1..4)
constexpr uint32_t kSelectTile = 226;            // u16: its tile in the select grid's portrait table
constexpr int kMinUsableMoves = 40;  // (EnsureMoveset: fewer usable moves than this - the move-set doesn't work)
bool g_moves_checked = false;        // (CheckModProfiles: the mods' moves checked since the profiles were set up)
// The profile ApplyRecords last set up for a mod's slot from its base (slot -> bytes). A slot that still reads as
// "blank" right after that set-up (one of its recorded placeholder versions equals the mod's own profile) was set up
// again on every frame by CheckModProfiles, three log lines each time (report 752e29: ids 66 and 253, ~100 lines a
// second on a phone). CheckModProfiles leaves a slot alone while it holds exactly what was set there.
std::map<uint32_t, std::vector<uint8_t>> g_set_up;
std::mutex g_set_up_mutex;
bool HoldsSetUp(uint32_t slot, const uint8_t* profile) {
  std::lock_guard lock(g_set_up_mutex);
  const auto it = g_set_up.find(slot);
  return it != g_set_up.end() && !std::memcmp(it->second.data(), profile, it->second.size());
}
// A log line said once per text (the same line again: nothing).
bool FirstTime(const std::string& line) {
  static std::set<std::string> seen;
  static std::mutex mu;
  std::lock_guard lock(mu);
  return seen.insert(line).second;
}
constexpr uint32_t kIdToIndex = 0x82DB3610;  // u16 per id
constexpr uint32_t kRecords = 0x82E407C0, kRecordSize = 260;
constexpr uint32_t kProfiles = 0x82E7C920, kProfileSize = 1056;
constexpr uint32_t kFullName = 34, kSecondName = 102, kShortName = 170, kNameLen = 32;
constexpr uint32_t kScale = 28;  // the superstar's height scale (4.12 fixed point)
constexpr uint32_t kSelectable = 221, kDlc = 257, kSamePerson = 228, kAbilities = 230;

struct Mod {
  std::string folder, name, short_name;
  fs::path dir;       // its folder (Mods/Superstars/<folder>, or OnlineMods/Superstars/<folder>@<crc>)
  bool temp = false;  // fetched from a session's host for this run (OnlineMods): never in saves, Universe, Threads
  uint32_t base = 0, slot = 0;
  // its key (Mods/Superstars/keys.txt, 400-999, never changes): its overlay files are named and their entries stamped
  // with it, whatever id the mod holds - the id's model / render lookups are answered with the key's entries (KeyAlias)
  uint32_t key = 0;
  std::string ch_guest, ssf_guest;  // the overlay files, as the game opens them
  std::vector<std::string> attire_guests;  // extra attires' pacs (manifest attire<N>=)
  uint32_t attires = 1;                    // attires it has (its pacs' EMD models)
  uint32_t signs = 0;                      // its own crowd signs (sign1..4.dds; crowd_signs.h)
  std::vector<fs::path> sign_files;
  std::string attire_names[4];             // (manifest attire<N>_name=; attire 1: the game's ORIGINAL ATTIRE)
  uint32_t attire_pairs = 0;               // guest: 4 x {u32 name string id, s32 unlock} (sub_828C4060)
  std::string song;                 // its theme: a USER PLAYLIST name ("" = the base's)
  int movie = 0;                    // its entrance movie: a user movie id (0 = the base's)
  fs::path theme_file, movie_file;  // (the files they came from: online_entrance_media.cpp compares them by hash)
  int music = 0;                    // a theme of the game's own (manifest music=1-253, when there's no song=; 0 = the base's)
  // every theme / movie the port has set for it (<folder>/.applied): a slot
  // still holding one of them (or the base's) follows the manifest; anything
  // else was the player's choice in the game and stays
  std::vector<std::string> songs_set;
  std::vector<int> movies_set;
  std::vector<int> musics_set;
  std::vector<int> entrances_set;  // (entrance= numbers set: a slot still holding one follows the manifest)
  int call = -1;  // name call: -1 the base's, else a Created Superstar nickname (0-83)
  // made with a fighting style (Mod Maker "Create a new superstar"): base= is
  // only its template - its own attributes, a nickname name call (The
  // Superstar unless call=) and the generic select render (unless its own)
  bool styled = false;
  int ratings[7] = {-1, -1, -1, -1, -1, -1, -1};
  fs::path voice;  // its own recorded name for the ring announcer (manifest voice=)
  // its loading picture (manifest loading=<file>, else the folder's load.dds; 1024 x 512 DXT5): the NOW LOADING
  // screen of a match it is in (arena_mods.cpp SetSuperstarLoading)
  fs::path loading;
  float call_gain = 0.0f;  // call_gain=<dB>: its level against the game's own calls (0 = as loud as they are)
  // a superstar the game's sound banks still have (manifest announcer=<NAME>,
  // e.g. JEFFHARDY): the ring announcer says it with the game's own
  // RA_*_<NAME>_* clips, in the categories where the base says its own name
  std::string version;  // (manifest version=)
  std::string announcer;
  // its hometown for the ring announcer (manifest hometown=<CITY>[,<STATE>]:
  // the game's own clips, RA_*_HTC_<CITY>_0 / RA_*_HTS_<STATE>_0, e.g.
  // hometown=CAMERONNC or hometown=DEATHVALLEY,PARTSUNKNOWN): the CAW
  // introduction ("from <city>, <state> ... <name>") with its name calls
  std::string hometown_city, hometown_state;
  // its own moves over the base's (manifest moves=<file>: lines "0xOFF=id",
  // a byte offset in the profile's move block, 0..0x1BF, and a move id)
  std::vector<std::pair<uint16_t, uint16_t>> moves;
  // the ids moves_port.py renumber moved its moves from (manifest renumbered=<old>><new> ...): a save made with the
  // older version holds the old ids - such a slot gets the new id (an old id of 16000 and up can be a 2011 record
  // with bits but no motions, which counts as usable: the save's move would play as nothing)
  std::map<uint16_t, uint16_t> renumbered;
  // its own list's slots whose move plays on another id since another pack shared its id (move_packs.h MovedMoveId):
  // a save made before holds the id the files write in that slot - only there the new one is put in; the same id
  // anywhere else is the other pack's move, the player's choice
  struct MovedSlot {
    uint16_t off, from, to;
  };
  std::vector<MovedSlot> moved_slots;
  int entrance = -1;            // entrance number (manifest entrance=; profile +0x1C0 +0x14..+0x18)
  int attire_entrance[4] = {-1, -1, -1, -1};  // per attire (manifest attire<N>_entrance=; EntranceForAttire)
  int attire_music[4] = {-1, -1, -1, -1};     // per attire: a theme of the game's own (attire<N>_music=1-253)
  int attire_titantron[4] = {-1, -1, -1, -1}; // per attire: a titantron of the game's own (attire<N>_titantron=)
  int victory = -1;  // its victory scene when it wins a singles match (manifest victory=; VictoryOfWinner)
  fs::path victory_song;  // its music when it wins (manifest victory_song= / victory_gain=: media_mods.h SetVictoryTrack)
  float victory_gain = 0.0f;
  // a created entrance (manifest cae=<file>: a whole 284-byte entrance block as the game holds it, big-endian -
  // its five scene parts are copied in: motion, pyro and the rest per scene, as CREATE AN ENTRANCE's ADVANCED
  // CREATION makes them); its parts' hash (.applied cae=) so a player's own later edit stays
  std::vector<uint8_t> cae;
  uint32_t cae_hash = 0;
  // what it puts into a profile (base, own moves, entrance numbers, created entrance, theme, movie, victory):
  // a save's profile for the slot made for another mod - or this one before an update - isn't kept (CheckSavedProfiles)
  uint32_t fingerprint = 0;
  uint32_t fingerprint_old = 0;  // (2.2.4's formula, with this run's theme name and movie number: marks and files from then)
  uint32_t fingerprint_227 = 0;  // (2.2.7's: the per-attire theme / titantron in even when unused - marks written by it)
  std::vector<uint32_t> caes_set;
  std::vector<uint8_t> abilities;  // (manifest abilities=a,b,...; record +230.., up to 8)
  // its height: a factor of the base's (manifest height=1.05; 0 = the base's)
  double height = 0;
  // its select / VS screen pose (manifest pose=): a superstar id (< 512, that
  // superstar's pose) or a pose motion id itself; 0 = its base's pose
  uint32_t pose = 0;
};
std::vector<Mod> g_mods;
std::vector<std::string> g_extra_mounts;  // other overlay pacs (smods:\<file>; AddOverlayMount)
constexpr uint32_t kAttireNameIds = 0xB100;                   // our string ids for attire names
std::vector<std::pair<uint32_t, uint32_t>> g_attire_names;  // string id -> guest text
rex::memory::Memory* g_memory = nullptr;
fs::path g_game;
bool g_mounted = false;

uint32_t Rd16(const uint8_t* p) { return uint32_t(p[0]) << 8 | p[1]; }
using svrfmt::Rd32, svrfmt::Wr32;

// A model pac's EMD entry names ("%06d%02d": character id, attire*10 + kind)
// get the slot's id, whichever character the pac was made for (the base's
// own or another one's). Same length: the directory is patched in place.
// (An EPK8 group header's count is in dwords: 4 per 16-byte entry.)
// `only` >= 0: an extra attire's pac - its attire `only` (usually 0) becomes
// attire `as`, the rest are put out of the way (id 999999). `drop`: attires
// (bit mask) of the main pac other pacs replace, put out of the way too.
bool RenameModel(svrfmt::Bytes& d, uint32_t to, int only = -1, int as = 0, uint32_t drop = 0) {
  if (d.size() < 0x4000 || std::memcmp(d.data(), "EPK8", 4)) return false;
  char b[8];
  std::snprintf(b, sizeof b, "%06u", to);
  int n = 0;
  for (size_t p = 0x800; p + 12 <= 0x4000;) {
    if (!std::memcmp(&d[p], "\0\0\0\0", 4)) break;
    const bool emd = !std::memcmp(&d[p], "EMD ", 4);
    const uint32_t entries = (uint32_t(d[p + 4]) | uint32_t(d[p + 5]) << 8) / 4;
    p += 12;
    for (uint32_t k = 0; k < entries && p + 16 <= 0x4000; ++k, p += 16) {
      if (!emd || !std::all_of(&d[p], &d[p + 8], [](uint8_t c) { return c >= '0' && c <= '9'; })) continue;
      const int attire = d[p + 6] - '0';
      const bool keep = only >= 0 ? attire == only : !(drop >> attire & 1);
      std::memcpy(&d[p], keep ? b : "999999", 6);
      if (keep && only >= 0) d[p + 6] = uint8_t('0' + as);
      n += keep;
    }
  }
  return n > 0;
}

// The other kinds of model a character's pac has for its attire 1 (kind = the
// entry name's last digit; 2 is the wrestler): the entrance gear superstars -
// Undertaker, CM Punk, John Cena, Shawn Michaels, John Morrison - have a kind 4
// ("%06d04": the coat / hat / shirt they come out in) -> bit mask of kinds.
// A NEW attire for one of them (attire 3 for Cena or Undertaker, through a
// guest pac or the pac overlay alike, with or without a kind 4 entry beside it)
// never finished loading the match: the loading screen waits for ever. Their
// third attires in the DLC (CM Punk's 00013122) come with the DLC's own
// chEtc.pac - per-attire character data a mod doesn't give yet. Until then
// they take replaced attires only (LoadAttireMods, the launchers' rule).
uint32_t ExtraKinds(const fs::path& pac, uint32_t id) {
  uint32_t kinds = 0;
  FILE* f = std::fopen(pac.string().c_str(), "rb");
  if (!f) return 0;
  svrfmt::Bytes d(0x4000);
  const bool ok = std::fread(d.data(), 1, d.size(), f) == d.size();
  std::fclose(f);
  if (!ok || std::memcmp(d.data(), "EPK8", 4)) return 0;
  char want[8];
  std::snprintf(want, sizeof want, "%06u", id);
  for (size_t p = 0x800; p + 12 <= 0x4000;) {
    if (!std::memcmp(&d[p], "\0\0\0\0", 4)) break;
    const bool emd = !std::memcmp(&d[p], "EMD ", 4);
    const uint32_t entries = (uint32_t(d[p + 4]) | uint32_t(d[p + 5]) << 8) / 4;
    p += 12;
    for (uint32_t k = 0; k < entries && p + 16 <= 0x4000; ++k, p += 16)
      if (emd && !std::memcmp(&d[p], want, 6) && d[p + 6] == '0' && d[p + 7] >= '0' && d[p + 7] <= '9' &&
          d[p + 7] != '2')
        kinds |= 1u << (d[p + 7] - '0');
  }
  return kinds;
}

// The base's select screen renders, renamed to the slot: an EPAC with
// SSFA / SSFB / SSFC.
// A mod's own select picture (render.dds 512 x 512 and render_small.dds
// 256 x 256, DXT5; the Mod Maker makes them) replaces the base's for every
// attire: SSFA and SSFB are the 512 picture, SSFC the small one. The game's
// entries are BPE-packed DDS; so are ours.
svrfmt::Bytes OwnRender(const fs::path& file, int size) {
  svrfmt::Bytes d;
  svrfmt::DdsInfo info;
  if (!svrfmt::ReadFile(file.string(), d) || !svrfmt::DdsInfoOf(d, info) || info.w != size || info.h != size)
    return {};
  return svrfmt::BpeEncode(d);  // (compressed: the render loader's buffer is sized for that)
}

bool BuildRenders(const fs::path& out, uint32_t base, uint32_t slot, const fs::path& folder, bool generic = false) {
  svrfmt::Bytes d;
  svrfmt::Epac src;
  if (!svrfmt::ReadFile((g_game / "pac" / "DLC_HD.pac").string(), d) || !svrfmt::EpacRead(d, src)) return false;
  const svrfmt::Bytes big = OwnRender(folder / "render.dds", 512), small = OwnRender(folder / "render_small.dds", 256);
  // (render_full.dds, optional: SSFB's own full-body picture; else SSFB is render.dds too)
  const svrfmt::Bytes full = OwnRender(folder / "render_full.dds", 512);
  auto own_for = [&](const std::string& type) -> const svrfmt::Bytes& {
    return type == "SSFC" ? small : (type == "SSFB" && !full.empty()) ? full : big;
  };
  svrfmt::Epac e;
  e.header = src.header;
  e.trailer = src.trailer;
  int n = 0;
  for (const auto& g : src.groups) {
    if (g.type != "SSFA" && g.type != "SSFB" && g.type != "SSFC") continue;
    svrfmt::EpacGroup og;
    og.type = g.type;
    for (const auto& en : g.entries) {
      const int key = std::atoi(en.name.c_str());
      if (generic) {  // (the game's silhouette, 9000, for every attire)
        if (key != 9000) continue;
        const svrfmt::Bytes& own = own_for(g.type);
        for (int a = 0; a < 4; ++a) {
          char gn[8];
          std::snprintf(gn, sizeof gn, "%04d", a * 1000 + int(slot));
          og.entries.push_back({gn, own.empty() ? en.data : own});
          ++n;
        }
        continue;
      }
      if (key % 1000 != int(base)) continue;
      char nm[8];
      std::snprintf(nm, sizeof nm, "%04d", (key / 1000) * 1000 + int(slot));
      const svrfmt::Bytes& own = own_for(g.type);
      og.entries.push_back({nm, own.empty() ? en.data : own});
      ++n;
    }
    if (!og.entries.empty()) e.groups.push_back(std::move(og));
  }
  if (!n) return false;
  svrfmt::Bytes o = svrfmt::EpacWrite(e);
  // (header +4: the directory's size - what the mount copies into the file
  // system's directory; DLC_HD's is far bigger)
  uint32_t toc = 0;
  for (const auto& g : e.groups) toc += 12 + 12 * uint32_t(g.entries.size());
  o[4] = uint8_t(toc), o[5] = uint8_t(toc >> 8), o[6] = uint8_t(toc >> 16), o[7] = uint8_t(toc >> 24);
  return svrfmt::WriteFile(out.string(), o);
}

// A mod's overlay file is rebuilt when its sources change: <out>.src holds
// each source's name, size and time as they were built from (times alone
// won't do: an installed mod's files carry the zip's old dates).
std::string Stamp(const std::vector<fs::path>& srcs) {
  // (the overlay format's version: a change rebuilds every overlay once -
  // 2: models kept within the match's vertex budget, FitModelBudget; "blood": blood overlays made, blood.h)
  std::string st = svr2011::BloodForAll() ? "overlay 2\nblood 2\n" :"overlay 2\n";
  std::error_code ec;
  for (const auto& p : srcs) {
    if (!fs::exists(p, ec)) continue;
    st += p.filename().string() + " " + std::to_string(static_cast<unsigned long long>(fs::file_size(p, ec))) + " " +
          std::to_string(static_cast<long long>(fs::last_write_time(p, ec).time_since_epoch().count())) + "\n";
  }
  return st;
}

bool Current(const fs::path& out, const std::vector<fs::path>& srcs) {
  std::error_code ec;
  if (!fs::exists(out, ec)) return false;
  std::string old;
  if (FILE* t = std::fopen((out.string() + ".src").c_str(), "rb")) {
    char buf[1024];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, t)) > 0) old.append(buf, n);
    std::fclose(t);
  }
  return old == Stamp(srcs);
}

void MarkCurrent(const fs::path& out, const std::vector<fs::path>& srcs) {
  if (FILE* t = std::fopen((out.string() + ".src").c_str(), "wb")) {
    const std::string st = Stamp(srcs);
    std::fwrite(st.data(), 1, st.size(), t);
    std::fclose(t);
  }
}

// Each mod keeps its id (Mods/Superstars/slots.txt: "<folder>\t<id>"): the
// saves hold the records by id, so adding or removing a mod moves no one.
std::vector<std::pair<std::string, uint32_t>> ReadSlots(const fs::path& file) {
  std::vector<std::pair<std::string, uint32_t>> out;
  if (FILE* t = std::fopen(file.string().c_str(), "rb")) {
    char line[512];
    while (std::fgets(line, sizeof line, t)) {
      std::string l = line;
      while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
      const size_t tab = l.rfind('\t');
      if (tab == std::string::npos) continue;
      const uint32_t id = uint32_t(std::atoi(l.c_str() + tab + 1));
      if (std::find(std::begin(kPool), std::end(kPool), id) != std::end(kPool) ||
          (svr2011::BigRosterOn() && id >= svr2011::kFirstHighId && id <= svr2011::kLastHighId))  // (big_roster: past 322)
        out.push_back({l.substr(0, tab), id});
    }
    std::fclose(t);
  }
  return out;
}

// Each mod's key (Mods/Superstars/keys.txt: "<folder>\t<key>"): ids its overlay files are stamped with, outside
// the game's (0-321) and under 1000 (a render's name is attire * 1000 + id, SSFA/%04d) - a mod can then hold any id,
// or none, with its files mounted once.
constexpr uint32_t kFirstKey = 400, kLastKey = 999;
constexpr uint32_t kNobodyId = 512;  // (the game's "nobody": never a new mod's key)
std::vector<std::pair<std::string, uint32_t>> ReadKeys(const fs::path& file) {
  std::vector<std::pair<std::string, uint32_t>> out;
  if (FILE* t = std::fopen(file.string().c_str(), "rb")) {
    char line[512];
    while (std::fgets(line, sizeof line, t)) {
      std::string l = line;
      while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
      const size_t tab = l.rfind('\t');
      if (tab == std::string::npos) continue;
      const uint32_t k = uint32_t(std::atoi(l.c_str() + tab + 1));
      if (k >= kFirstKey && k <= kLastKey) out.push_back({l.substr(0, tab), k});
    }
    std::fclose(t);
  }
  return out;
}

// A mod's theme and entrance movie (manifest song= / movie=, files in its
// folder) go where USER PLAYLIST and USER MOVIES find them, as Community
// Creations downloads do: the song as "<Music>/<name>.<ext>" (a playlist named
// after the mod), the movie (a 320x320 .bik, the launcher's Movies tab makes
// them) as "<Custom Movies>/<name>.bik" with a user movie id.
std::string FileName(std::string s) {
  for (char& c : s)
    if (c == '\\' || c == '/' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|')
      c = '_';
  if (s.size() > 39) s.resize(39);  // (the entrance keeps 39 characters of the playlist name)
  return s;
}

// The movie's file name: plain letters ("Demon Finn Bálor" -> "Demon Finn Balor") - the game's paths are 8-bit and
// USER MOVIES skips a name with accents, so such a mod's entrance played titantron 999 (2.1.7 report, Discovery 36 /
// 103). The folder's, or "mod <hash of the folder>", where the name has no plain letters at all.
std::string MovieName(const std::string& name, const std::string& folder) {
  const auto plain = [](const std::string& utf8) {
    std::string s;
    for (wchar_t c : fs::u8path(utf8).wstring()) {
      const wchar_t f = ascii_fold_char(c);
      if (f >= 32 && f < 127) s += char(f);
    }
    return s.find_first_not_of(" ._-") == std::string::npos ? std::string() : FileName(s);
  };
  std::string n = plain(name);
  if (n.empty()) n = plain(folder);
  return n.empty() ? fmt::format("mod {:08X}", uint32_t(std::hash<std::string>{}(folder))) : n;
}

bool CopyIfChanged(const fs::path& from, const fs::path& to) {
  std::error_code ec, e1, e2;
  // (same size and not older: kept - a re-encoded theme can keep its size)
  if (fs::exists(to, ec) && fs::file_size(to, ec) == fs::file_size(from, ec) &&
      fs::last_write_time(to, e1) >= fs::last_write_time(from, e2))
    return true;
  fs::create_directories(to.parent_path(), ec);
  return fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
}

// The Music folder's playlist names the port gave mods' themes (Music\.mod_themes: "<name>\t<mod folder>"): a
// playlist name is both what USER PLAYLIST shows and what an entrance keeps, so two mods - or a mod and a player's
// own song - with the same name played one file (2.1.3 report: themes swapped between converted superstars).
std::map<std::string, std::string> g_theme_owner;
bool g_theme_owner_read = false;

fs::path ThemeOwnersFile() {
  const fs::path music = svr2011::UserMusicFolder();
  return music.empty() ? fs::path() : music / ".mod_themes";
}

void ReadThemeOwners() {
  if (g_theme_owner_read) return;
  g_theme_owner_read = true;
  std::ifstream in(ThemeOwnersFile());
  for (std::string l; std::getline(in, l);) {
    if (!l.empty() && l.back() == '\r') l.pop_back();
    if (const size_t t = l.find('\t'); t != std::string::npos) g_theme_owner[l.substr(0, t)] = l.substr(t + 1);
  }
}

void WriteThemeOwners() {
  std::ofstream out(ThemeOwnersFile(), std::ios::trunc);
  for (const auto& [name, folder] : g_theme_owner) out << name << '\t' << folder << '\n';
}

bool SameBytes(const fs::path& a, const fs::path& b) {
  std::error_code ec;
  if (fs::file_size(a, ec) != fs::file_size(b, ec) || ec) return false;
  std::ifstream fa(a, std::ios::binary), fb(b, std::ios::binary);
  char x[65536], y[65536];
  while (fa && fb) {
    fa.read(x, sizeof x), fb.read(y, sizeof y);
    if (fa.gcount() != fb.gcount() || std::memcmp(x, y, size_t(fa.gcount()))) return false;
  }
  return true;
}

// The playlist name a mod's theme gets: the mod's name, unless another mod owns it or the player has a song /
// playlist of that name - then "<name> [<mod folder>]" (39 characters, as the entrance keeps). A song file the port
// wrote before this list existed (the same bytes as the mod's theme) is the mod's own.
std::string ThemeName(const Mod& m, const fs::path& music, const fs::path& theme) {
  ReadThemeOwners();
  const std::string plain = FileName(m.name);
  // Names are compared ignoring case: the Music folder's file names do (Windows), and the game finds an entrance's
  // song by the exact name it was given (report 690443: the player's "BROCK LESNAR.mp3" was there; the mod's theme
  // "Brock Lesnar" was copied onto it - his song overwritten - and listed as "BROCK LESNAR", so the entrance found no
  // "Brock Lesnar" and played nothing). A file of the name in another case with other bytes is the player's: the mod
  // takes its tagged name. With the theme's own bytes it is the port's copy: renamed to the mod's case.
  auto lower = [](std::string s) {
    for (char& c : s) c = char(std::tolower(uint8_t(c)));
    return s;
  };
  std::vector<fs::path> recase;  // (the port's copies under the name in another case)
  auto taken = [&](const std::string& n) {
    recase.clear();
    const auto it = g_theme_owner.find(n);
    if (it != g_theme_owner.end() && it->second != m.folder) return true;
    std::error_code ec;
    if (fs::is_directory(music / n, ec)) return true;
    for (const auto& e : fs::directory_iterator(music, ec)) {
      if (!e.is_regular_file(ec) || lower(e.path().stem().string()) != lower(n)) continue;
      const bool same = SameBytes(e.path(), theme);
      if (e.path().stem().string() == n) {
        if (it == g_theme_owner.end() && !same) return true;  // (a player's own song - or the port's, before the list)
        continue;
      }
      if (!same) return true;  // (another case, other bytes: the player's)
      recase.push_back(e.path());
    }
    return false;
  };
  std::string name = plain;
  if (taken(name)) {
    const std::string tag = " [" + m.folder.substr(0, 30) + "]";
    name = FileName(plain.substr(0, plain.size() + tag.size() > 39 ? 39 - tag.size() : plain.size()) + tag);
    taken(name);  // (the tagged name's own copies in another case)
  }
  for (const fs::path& f : recase) {  // (a case-only rename: through a temporary name)
    std::error_code ec;
    const fs::path tmp = fs::path(f).concat(".recase"), to = f.parent_path() / fs::u8path(name + f.extension().string());
    fs::rename(f, tmp, ec);
    if (!ec) fs::rename(tmp, to, ec);
    REXLOG_INFO("[svr2011] superstar mods: {}: theme file {} renamed to {} (the entrance names it so){}", m.folder,
                f.filename().string(), to.filename().string(), ec ? " - failed: " + ec.message() : "");
  }
  if (g_theme_owner[name] != m.folder) g_theme_owner[name] = m.folder, WriteThemeOwners();
  return name;
}

void InstallMedia(Mod& m, const fs::path& folder, const std::string& song, const std::string& movie, float song_gain) {
  std::error_code ec;
  if (!song.empty() && fs::exists(folder / song, ec)) {
#if defined(__SWITCH__)
    const fs::path music = svr2011::SongPlays(folder / song) ? svr2011::UserMusicFolder() : fs::path();
#else
    const fs::path music = svr2011::UserMusicFolder();
#endif
    const std::string theme = music.empty() ? std::string() : ThemeName(m, music, folder / song);
    const fs::path to = music / (theme + fs::path(song).extension().string());
    if (!music.empty() && CopyIfChanged(folder / song, to)) {
      m.song = theme;
      m.theme_file = folder / song;
      svr2011::SetSongGain(to, song_gain);
    }
  }
  // (an .mp4: played HD where the platform decodes it, else its .bik of the
  // same name - the Mod Maker makes both; hd_movies.h)
  const bool mp4 = !movie.empty() && fs::path(movie).extension() == ".mp4";
  const std::string bik = mp4 ? fs::path(movie).replace_extension(".bik").string() : movie;
  if (!movie.empty() && fs::path(bik).extension() == ".bik") {
    const fs::path movies = svr2011::UserMoviesFolder();
    const std::string file = MovieName(m.name, m.folder) + ".bik";
    bool ok = !movies.empty() && fs::exists(folder / bik, ec) && CopyIfChanged(folder / bik, movies / file);
    if (mp4 && !movies.empty() && fs::exists(folder / movie, ec) && svr2011::RegisterHdMovie(file, folder / movie)) ok = true;
    if (ok) {
      m.movie = svr2011::ReserveUserMovie(file);
      m.movie_file = folder / movie;
      svr2011::FinishUserMovie(file);
    }
  }
  if (!m.song.empty() || m.movie)
    REXLOG_INFO("[svr2011] superstar mods: {}: theme \"{}\", movie {}", m.name, m.song, m.movie);
}

// The profile's entrance (profile +0x1C0, 284 bytes; re_entrance): music id
// u16 at +0x10 (254 = USER PLAYLIST, by the name at +0xCC, UTF-16BE), movie
// id u16 at +0x12. The base's motions and pyro stay (+0xC7 = 0: default).
constexpr uint32_t kEntrance = 0x1C0, kMusic = 0x10, kMovie = 0x12, kSongName = 0xCC, kUserPlaylist = 254;
std::string SongOf(const uint8_t* e) {  // the USER PLAYLIST name (ASCII part)
  std::string n;
  for (uint32_t i = 0; i < 40; ++i) {
    const uint16_t c = uint16_t(e[kSongName + 2 * i] << 8 | e[kSongName + 2 * i + 1]);
    if (!c) break;
    n.push_back(c < 128 ? char(c) : '?');
  }
  return n;
}

// A fresh profile (the base's copied): the mod's own moves (big-endian u16
// move ids at byte offsets in the move block, below the entrance) and its
// entrance number (+0x14, and the alternates +0x16, +0x18).
// A move the game has no usable record for (none, or one 2011 kept for a cut
// move: no category, no motion) stays the base's: such ids froze or crashed
// the game in matches and in CREATE A MOVESET (players' mods made elsewhere).
void SetOwnMoves(uint8_t* profile, const Mod& m) {
  std::string skipped;
  for (const auto& [off, id] : m.moves) {
    if (off + 1u >= kEntrance) continue;
    if (svr2011::MoveUsable(id) == 0) {
      skipped += fmt::format(" 0x{:03X}={}", off, id);
      continue;
    }
    profile[off] = uint8_t(id >> 8), profile[off + 1] = uint8_t(id);
  }
  if (!skipped.empty() && FirstTime(m.folder + " kept:" + skipped))
    REXLOG_WARN("[svr2011] superstar mods: {}: moves the game doesn't have, the base's kept:{}", m.folder, skipped);
  if (m.entrance >= 0)
    for (uint32_t k : {0x14u, 0x16u, 0x18u})
      profile[kEntrance + k] = uint8_t(m.entrance >> 8), profile[kEntrance + k + 1] = uint8_t(m.entrance);
}

// The mod's fingerprint (Mod::fingerprint): FNV-1a over what the mod itself puts into a profile - its base, own
// moves, entrance numbers, created entrance, game theme (music=) and victory. Not what the port gives it at install:
// the theme's playlist name ("<name> [<folder>]" when the name is taken) and the movie number (the first free one,
// which moves as other mods take the numbers below it - report 690443: Brock Lesnar's 744 -> 745 -> 747, so his
// saved profile read as "made for an older brock_lesnar" and was handed over at every start, his entrance and
// move edits lost). SetEntranceMedia brings a slot's theme and movie up to date without a handover.
// `old`: 2.2.4's formula (the name and number in) - marks and per-mod files written by it still match.
// A key added later goes in only when the mod uses it, so every mod without it keeps the fingerprint it had: 2.2.7
// hashed the per-attire theme / titantron (attire<N>_music= / _titantron=) for every mod, unused (-1) too, and every
// mod slot's moveset and entrance edits were handed over as "made for an older <folder>" at the first 2.2.7 start.
// `v227`: that formula - marks and per-mod files written by 2.2.7 still match.
uint32_t Fingerprint(const Mod& m, bool old = false, bool v227 = false) {
  uint32_t h = 2166136261u;
  const auto add = [&](const void* p, size_t n) {
    for (size_t i = 0; i < n; ++i) h = (h ^ static_cast<const uint8_t*>(p)[i]) * 16777619u;
  };
  const auto add_int = [&](int64_t v) { add(&v, sizeof v); };
  const auto used = [](const int (&a)[4]) { return std::any_of(std::begin(a), std::end(a), [](int v) { return v != -1; }); };
  add_int(m.base);
  for (const auto& [off, id] : m.moves) add_int(int64_t(off) << 16 | id);
  add_int(m.entrance);
  for (int e : m.attire_entrance) add_int(e);
  if (v227 || used(m.attire_music) || used(m.attire_titantron)) {
    for (int e : m.attire_music) add_int(e);
    for (int e : m.attire_titantron) add_int(e);
  }
  add(m.cae.data(), m.cae.size());
  if (old) {
    add(m.song.data(), m.song.size());
    add_int(m.movie);
  } else {
    add("fp2", 3);  // (never equal to an old one by chance of layout)
  }
  add_int(m.music);
  add_int(m.victory);
  return h;
}
bool SameVersion(const Mod& m, uint32_t fp) {
  return fp == m.fingerprint || fp == m.fingerprint_old || fp == m.fingerprint_227;
}

// A created entrance's part of the entrance block (docs/ENTRANCE_ATTIRES.md 1): the five scene parts (34 bytes each
// from +0x1C: motion +14, pyro +10 (5000 = none), ...) and the created-entrance flags +0xC6..+0xC9 (+0xC7 != 0: the
// per-scene parts play instead of the single number at +0x14).
constexpr uint32_t kCaeSize = 284, kCaeFrom = 0x1C, kCaeTo = 0xCA;
uint32_t CaeHash(const uint8_t* e) {
  uint32_t h = 2166136261u;
  for (uint32_t k = kCaeFrom; k < kCaeTo; ++k) h = (h ^ e[k]) * 16777619u;
  return h;
}

// The mod's created entrance (cae=) into the profile while the slot's parts are the base's or one the port set
// before: a player's own CREATE AN ENTRANCE edit stays.
void SetCaeParts(uint8_t* e, const Mod& m, const uint8_t* b) {
  if (m.cae.size() != kCaeSize) return;
  const uint32_t now = CaeHash(e);
  if (now == m.cae_hash) return;
  if (std::memcmp(e + kCaeFrom, b + kCaeFrom, kCaeTo - kCaeFrom) &&
      std::find(m.caes_set.begin(), m.caes_set.end(), now) == m.caes_set.end())
    return;
  std::memcpy(e + kCaeFrom, m.cae.data() + kCaeFrom, kCaeTo - kCaeFrom);
  REXLOG_INFO("[svr2011] superstar mods: id {} entrance: created entrance from the mod (scene motions {} {} {} {} {})", m.slot,
              e[kCaeFrom + 14] << 8 | e[kCaeFrom + 15], e[kCaeFrom + 48] << 8 | e[kCaeFrom + 49],
              e[kCaeFrom + 82] << 8 | e[kCaeFrom + 83], e[kCaeFrom + 116] << 8 | e[kCaeFrom + 117],
              e[kCaeFrom + 150] << 8 | e[kCaeFrom + 151]);
}

// The profile's entrance music and movie follow the mod's manifest while they
// are still what the port set before or the base's (`base_profile`): a new
// theme or movie added to an installed mod reaches a slot a save already has.
void SetEntranceMedia(uint8_t* profile, const Mod& m, const uint8_t* base_profile) {
  uint8_t* e = profile + kEntrance;
  uint8_t before[0x100];
  std::memcpy(before, e, sizeof before);
  const uint8_t* b = base_profile + kEntrance;
  const uint16_t music = uint16_t(e[kMusic] << 8 | e[kMusic + 1]);
  const bool ours = (music == kUserPlaylist &&
                     std::find(m.songs_set.begin(), m.songs_set.end(), SongOf(e)) != m.songs_set.end()) ||
                    std::find(m.musics_set.begin(), m.musics_set.end(), int(music)) != m.musics_set.end();
  const bool bases = !std::memcmp(e + kMusic, b + kMusic, 2) &&
                     (music != kUserPlaylist || !std::memcmp(e + kSongName, b + kSongName, 80));
  if (ours || bases) {
    if (!m.song.empty()) {
      e[kMusic] = 0, e[kMusic + 1] = uint8_t(kUserPlaylist);
      for (uint32_t i = 0; i < 40; ++i) {
        const uint16_t c = i < m.song.size() && i < 39 ? uint8_t(m.song[i]) : 0;
        e[kSongName + 2 * i] = uint8_t(c >> 8), e[kSongName + 2 * i + 1] = uint8_t(c);
      }
    } else {
      std::memcpy(e + kMusic, b + kMusic, 2);
      std::memcpy(e + kSongName, b + kSongName, 80);
      if (m.music) e[kMusic] = uint8_t(m.music >> 8), e[kMusic + 1] = uint8_t(m.music);  // (a theme of the game's own)
    }
  }
  const int movie = e[kMovie] << 8 | e[kMovie + 1];
  if (std::find(m.movies_set.begin(), m.movies_set.end(), movie) != m.movies_set.end() ||
      !std::memcmp(e + kMovie, b + kMovie, 2)) {
    if (m.movie) e[kMovie] = uint8_t(m.movie >> 8), e[kMovie + 1] = uint8_t(m.movie);
    else std::memcpy(e + kMovie, b + kMovie, 2);
  }
  // The entrance number (+0x14, alternates +0x16 / +0x18) the same way: the manifest's entrance= while
  // the slot holds one the port set before, the base's, or none (0 / 0xFFFF: a save made while the slot
  // was a placeholder - CREATE AN ENTRANCE opened the Sandman's slot on 0). A player's own pick stays.
  if (m.entrance >= 0) {
    const int now = e[0x14] << 8 | e[0x15];
    const int base_e = b[0x14] << 8 | b[0x15];
    if (now == 0 || now == 0xFFFF || now == base_e ||
        std::find(m.entrances_set.begin(), m.entrances_set.end(), now) != m.entrances_set.end())
      for (uint32_t k : {0x14u, 0x16u, 0x18u})
        e[k] = uint8_t(m.entrance >> 8), e[k + 1] = uint8_t(m.entrance);
  }
  SetCaeParts(e, m, b);
  if (std::memcmp(before, e, sizeof before) &&
      FirstTime(fmt::format("entrance {} {} {}", m.slot, int(e[kMusic] << 8 | e[kMusic + 1]),
                            int(e[kMovie] << 8 | e[kMovie + 1]))))
    REXLOG_INFO("[svr2011] superstar mods: id {} entrance: music {}{}, movie {}", m.slot,
                int(e[kMusic] << 8 | e[kMusic + 1]), m.song.empty() ? "" : " (" + m.song + ")",
                int(e[kMovie] << 8 | e[kMovie + 1]));
}

// What a player can change in a mod slot's profile with CREATE A MOVESET / CREATE AN ENTRANCE: the move block, the
// entrance numbers and the created entrance's parts - FNV-1a over them. Not the theme and movie (the port's to set,
// SetEntranceMedia). A slot whose saved profile hashes as the mod's own profile did when the save was written was never
// edited: a newer version of the mod may replace it. One that differs holds the player's edits: kept, whatever the
// mod's version (CheckSavedProfiles, ReadModSave).
uint32_t OwnHash(const uint8_t* profile) {
  uint32_t h = 2166136261u;
  const auto add = [&](uint32_t from, uint32_t to) {
    for (uint32_t i = from; i < to; ++i) h = (h ^ profile[i]) * 16777619u;
  };
  add(0, kEntrance);
  add(kEntrance + 0x14, kEntrance + 0x1A);
  add(kEntrance + kCaeFrom, kEntrance + kCaeTo);
  return h;
}
// The same, in two parts (2.2.8, the user: an update brings the mod's new moves to a slot whose entrance the player
// edited, and the other way round): the moves part - everything before the entrance block (the moves) - and the
// entrance part - the entrance numbers and the created entrance. Each part of a slot is the player's if it differs
// from the mod's own at the save, else the mod's new one goes in (CheckSavedProfiles, ReadModSave).
uint32_t OwnHashMoves(const uint8_t* profile) {
  uint32_t h = 2166136261u;
  for (uint32_t i = 0; i < kEntrance; ++i) h = (h ^ profile[i]) * 16777619u;
  return h;
}
uint32_t OwnHashEntrance(const uint8_t* profile) {
  uint32_t h = 2166136261u;
  for (uint32_t i = kEntrance + 0x14; i < kEntrance + 0x1A; ++i) h = (h ^ profile[i]) * 16777619u;
  for (uint32_t i = kEntrance + kCaeFrom; i < kEntrance + kCaeTo; ++i) h = (h ^ profile[i]) * 16777619u;
  return h;
}
// The profile the mod itself gives its slot (as a handover makes it, ApplyRecords): the base's, with the slot's Threads
// entries, the mod's own moves and entrance and its created entrance. false: the base isn't in the roster.
bool OwnProfile(const uint8_t* base, const Mod& m, uint8_t* out) {
  const uint32_t bi = svr2011::RosterIndex(base, m.base);
  if (bi >= 512) return false;
  const uint8_t* bp = base + svr2011::RosterEntry(kProfiles, kProfileSize, bi);
  std::memcpy(out, bp, kProfileSize);
  svr2011::ThreadsSlots(out, m.folder);
  SetOwnMoves(out, m);
  SetCaeParts(out + kEntrance, m, bp + kEntrance);
  return true;
}
// A slot whose saved profile the player edited in one part only (OwnHashMoves / OwnHashEntrance): the other part from
// the mod's own profile now - the moves part as a whole, the entrance part's numbers and created entrance (then the
// theme and movie brought up to date as for any slot, SetEntranceMedia). `bp`: the base's profile.
void TakeOwnParts(const uint8_t* base, const Mod& m, uint8_t* sp, const uint8_t* bp, bool moves, bool entrance) {
  std::vector<uint8_t> own(kProfileSize);
  if ((!moves && !entrance) || !OwnProfile(base, m, own.data())) return;
  if (moves) std::memcpy(sp, own.data(), kEntrance);
  if (entrance) {
    std::memcpy(sp + kEntrance + 0x14, own.data() + kEntrance + 0x14, 6);
    std::memcpy(sp + kEntrance + kCaeFrom, own.data() + kEntrance + kCaeFrom, kCaeTo - kCaeFrom);
    SetEntranceMedia(sp, m, bp);
  }
}

// The guard against another reset of every player's edits: the fingerprints (all three formulas) and the own hash of
// fixed fixture mods must stay these values. A change to Fingerprint() or OwnHash() that alters one logs an error at
// every start - and so in every test run's error count - until the old value is still accepted (SameVersion) and the
// table is brought up to date with it. (Fixtures: a mod with moves and an entrance; one with a theme, victory and
// per-attire entrances; one with the per-attire theme and titantron in use.)
void FingerprintSelfCheck() {
  struct Fixture {
    const char* name;
    uint32_t fp, fp_old, fp_227;
  };
  static constexpr Fixture kExpect[] = {
      {"moves", 0x3ADC4370, 0xCAD917D4, 0xD036AEB0},
      {"theme", 0xD5E2439F, 0x4CCBC374, 0xD95BEBDF},
      {"attire_media", 0xB64F4349, 0x0ACB2E1F, 0xB64F4349},
  };
  static constexpr uint32_t kOwnExpect = 0x3D69FBBD, kOwnMovesExpect = 0x408919C5, kOwnEntranceExpect = 0xDCA4BFBD;
  Mod f[3];
  f[0].base = 112, f[0].moves = {{0x006, 745}, {0x008, 7014}, {0x022, 3583}}, f[0].entrance = 535;
  f[1].base = 105, f[1].moves = {{0x010, 7013}}, f[1].music = 42, f[1].victory = 3, f[1].attire_entrance[1] = 512;
  f[1].song = "Theme", f[1].movie = 744;
  f[2].base = 120, f[2].entrance = 505, f[2].attire_music[0] = 17, f[2].attire_titantron[2] = 9;
  std::string bad;
  for (int i = 0; i < 3; ++i) {
    const uint32_t a = Fingerprint(f[i]), b = Fingerprint(f[i], true), c = Fingerprint(f[i], false, true);
    if (a != kExpect[i].fp || b != kExpect[i].fp_old || c != kExpect[i].fp_227)
      bad += fmt::format(" {}: {:08X} {:08X} {:08X}", kExpect[i].name, a, b, c);
  }
  uint8_t prof[kProfileSize];
  for (uint32_t i = 0; i < kProfileSize; ++i) prof[i] = uint8_t(i * 7 + 3);
  if (const uint32_t o = OwnHash(prof); o != kOwnExpect) bad += fmt::format(" own: {:08X}", o);
  if (const uint32_t o = OwnHashMoves(prof); o != kOwnMovesExpect) bad += fmt::format(" own moves: {:08X}", o);
  if (const uint32_t o = OwnHashEntrance(prof); o != kOwnEntranceExpect) bad += fmt::format(" own entrance: {:08X}", o);
  if (!bad.empty())
    REXLOG_ERROR("[svr2011] superstar mods: the mod fingerprint / own-profile hash changed (now{}) - every player's mod "
                 "slot edits would be handed over: keep the old values accepted (SameVersion) and update "
                 "FingerprintSelfCheck's table", bad);
}

// <folder>/.applied: "song=<name>" / "movie=<id>" / "music=<id>" / "entrance=<n>" lines, all ever set.
void ReadApplied(Mod& m, const fs::path& folder) {
  if (FILE* t = std::fopen((folder / ".applied").string().c_str(), "rb")) {
    char line[256];
    while (std::fgets(line, sizeof line, t)) {
      std::string l = line;
      while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
      if (l.rfind("song=", 0) == 0) m.songs_set.push_back(l.substr(5));
      if (l.rfind("movie=", 0) == 0) m.movies_set.push_back(std::atoi(l.c_str() + 6));
      if (l.rfind("music=", 0) == 0) m.musics_set.push_back(std::atoi(l.c_str() + 6));
      if (l.rfind("entrance=", 0) == 0) m.entrances_set.push_back(std::atoi(l.c_str() + 9));
      if (l.rfind("cae=", 0) == 0) m.caes_set.push_back(uint32_t(std::strtoul(l.c_str() + 4, nullptr, 16)));
    }
    std::fclose(t);
  }
  bool add_song = !m.song.empty() && std::find(m.songs_set.begin(), m.songs_set.end(), m.song) == m.songs_set.end();
  bool add_movie = m.movie && std::find(m.movies_set.begin(), m.movies_set.end(), m.movie) == m.movies_set.end();
  bool add_entrance = m.entrance >= 0 &&
                      std::find(m.entrances_set.begin(), m.entrances_set.end(), m.entrance) == m.entrances_set.end();
  bool add_music = m.music && std::find(m.musics_set.begin(), m.musics_set.end(), m.music) == m.musics_set.end();
  bool add_cae = m.cae_hash && std::find(m.caes_set.begin(), m.caes_set.end(), m.cae_hash) == m.caes_set.end();
  if (!add_song && !add_movie && !add_entrance && !add_music && !add_cae) return;
  if (FILE* t = std::fopen((folder / ".applied").string().c_str(), "ab")) {
    if (add_song) std::fprintf(t, "song=%s\n", m.song.c_str()), m.songs_set.push_back(m.song);
    if (add_movie) std::fprintf(t, "movie=%d\n", m.movie), m.movies_set.push_back(m.movie);
    if (add_entrance) std::fprintf(t, "entrance=%d\n", m.entrance), m.entrances_set.push_back(m.entrance);
    if (add_music) std::fprintf(t, "music=%d\n", m.music), m.musics_set.push_back(m.music);
    if (add_cae) std::fprintf(t, "cae=%08x\n", m.cae_hash), m.caes_set.push_back(m.cae_hash);
    std::fclose(t);
  }
}

// Which attires (bit mask) a model pac has for character `id` (its EMD names).
uint32_t AttireMask(const fs::path& pac, uint32_t id) {
  uint32_t mask = 0;
  FILE* f = std::fopen(pac.string().c_str(), "rb");
  if (!f) return 0;
  svrfmt::Bytes d(0x4000);
  const bool ok = std::fread(d.data(), 1, d.size(), f) == d.size();
  std::fclose(f);
  if (!ok || std::memcmp(d.data(), "EPK8", 4)) return 0;
  char want[8];
  std::snprintf(want, sizeof want, "%06u", id);
  for (size_t p = 0x800; p + 12 <= 0x4000;) {
    if (!std::memcmp(&d[p], "\0\0\0\0", 4)) break;
    const bool emd = !std::memcmp(&d[p], "EMD ", 4);
    const uint32_t entries = (uint32_t(d[p + 4]) | uint32_t(d[p + 5]) << 8) / 4;
    p += 12;
    for (uint32_t k = 0; k < entries && p + 16 <= 0x4000; ++k, p += 16)
      if (emd && !std::memcmp(&d[p], want, 6) && d[p + 6] >= '0' && d[p + 6] <= '3' && d[p + 7] == '2')
        mask |= 1u << (d[p + 6] - '0');
  }
  return mask;
}

// The attires a model pac has whatever character id its entries carry (a superstar mod's ch.pac keeps the id of the
// superstar it was made from): attire digit -> bit, EMD kind 2 entries.
uint32_t AnyAttireMask(const fs::path& pac) {
  uint32_t mask = 0;
  FILE* f = std::fopen(pac.string().c_str(), "rb");
  if (!f) return 0;
  svrfmt::Bytes d(0x4000);
  const bool ok = std::fread(d.data(), 1, d.size(), f) == d.size();
  std::fclose(f);
  if (!ok || std::memcmp(d.data(), "EPK8", 4)) return 0;
  for (size_t p = 0x800; p + 12 <= 0x4000;) {
    if (!std::memcmp(&d[p], "\0\0\0\0", 4)) break;
    const bool emd = !std::memcmp(&d[p], "EMD ", 4);
    const uint32_t entries = (uint32_t(d[p + 4]) | uint32_t(d[p + 5]) << 8) / 4;
    p += 12;
    for (uint32_t k = 0; k < entries && p + 16 <= 0x4000; ++k, p += 16)
      if (emd && d[p + 6] >= '0' && d[p + 6] <= '3' && d[p + 7] == '2') mask |= 1u << (d[p + 6] - '0');
  }
  return mask;
}

// Attire mods for a superstar MOD (suggestion cc6fbd: many mods of one superstar as one superstar's attires):
// Mods\Attires\<folder> with type=attire, superstar=mod:<the superstar mod's folder>, attire=new and its model. The
// superstar mod takes them after its own attires, as attire<N>= files (folder order A-Z, 4 attires at most).
struct ModAttire {
  fs::path model;
  std::string folder, name;
  int entrance = -1;
};
std::map<std::string, std::vector<ModAttire>> g_mod_attires;  // lower-case superstar mod folder -> its attire mods
bool g_mod_attires_read = false;

std::string LowerAscii(std::string s) {
  for (char& c : s) c = char(std::tolower(uint8_t(c)));
  return s;
}

const std::vector<ModAttire>& AttiresForMod(const std::string& folder) {
  if (!g_mod_attires_read) {
    g_mod_attires_read = true;
    std::error_code ec;
    std::vector<fs::path> dirs;
    for (const auto& e : fs::directory_iterator(g_game / "Mods" / "Attires", ec))
      if (svr2011::IsModOn(e) && fs::exists(e.path() / "manifest.txt", ec))
        dirs.push_back(e.path());
    std::sort(dirs.begin(), dirs.end());
    for (const auto& d : dirs) {
      std::string type, star, model = "attire.pac";
      ModAttire a;
      a.folder = d.filename().string();
      if (FILE* t = std::fopen((d / "manifest.txt").string().c_str(), "rb")) {
        char line[512];
        while (std::fgets(line, sizeof line, t)) {
          std::string l(line);
          while (!l.empty() && (l.back() == '\n' || l.back() == '\r' || l.back() == ' ')) l.pop_back();
          const size_t eq = l.find('=');
          if (eq == std::string::npos || l[0] == '#') continue;
          const std::string k = l.substr(0, eq), v = l.substr(eq + 1);
          if (k == "type") type = v;
          else if (k == "superstar") star = v;
          else if (k == "name") a.name = v.substr(0, 31);
          else if (k == "model" && !v.empty()) model = v;
          else if (k == "entrance") a.entrance = std::clamp(std::atoi(v.c_str()), 0, 65535);
        }
        std::fclose(t);
      }
      if (type != "attire" || star.rfind("mod:", 0) != 0 || star.size() <= 4) continue;
      a.model = d / fs::u8path(model);
      if (!fs::exists(a.model, ec)) {
        REXLOG_WARN("[svr2011] attire mods: {}: no {} - left out", a.folder, model);
        continue;
      }
      g_mod_attires[LowerAscii(star.substr(4))].push_back(std::move(a));
    }
  }
  static const std::vector<ModAttire> kNone;
  const auto it = g_mod_attires.find(LowerAscii(folder));
  return it == g_mod_attires.end() ? kNone : it->second;
}

// ---- A wrestler's vertex memory in a match (tools/model_budget.py)
// Each wrestler's model gets a 768 KB physical window (the game's XMemAlloc
// allocator 128): 192 pages of 4 KB. The loader (sub_826E73F8) makes a vertex
// buffer (vertices x 32 bytes with one weight block, x 44 with 2-4) and an
// index buffer (x 2) per mesh, each rounded up to pages. Over 192 the next one
// gets nothing and the match load crashes (an unchecked null). The largest
// stock models fill it exactly. A mod's model over it: its blood overlays
// (children 0x7532, 0x7531, 0x7530; stock ch164 has none) are left out of the
// overlay copy until it fits, else the mod is left out - with a log line. With the big-model memory (model_mem.cpp:
// a full window takes fallback memory) the limit is ModelPageLimit() pages (caw_limits.h), not 192.

uint32_t JboyPages(const svrfmt::Bytes& d) {
  if (d.size() < 0x48 || std::memcmp(d.data(), "JBOY", 4)) return 0;
  auto r32 = [&](size_t o) -> uint32_t { return o + 4 <= d.size() ? Rd32(&d[o]) : 0; };
  constexpr size_t B = 8;
  const uint32_t nmesh = r32(0x18), mptr = r32(0x1C);
  uint32_t pages = 0;
  for (uint32_t i = 0; i < nmesh && i < 4096; ++i) {
    const size_t o = B + mptr + 0xB4 * size_t(i);
    if (o + 0xB4 > d.size()) break;
    const uint32_t verts = r32(o), strips = r32(o + 4), blocks = r32(o + 0x5C), iptr = r32(o + 0x98);
    uint64_t idx = 0;
    for (uint32_t k = 0; k < strips && k < 4096; ++k) idx += r32(B + iptr + 12 * size_t(k) + 4);
    const uint64_t vb = uint64_t(verts) * (blocks <= 1 ? 32 : 44), ib = idx * 2;
    pages += uint32_t((vb + 4095) / 4096 + (ib + 4095) / 4096);
  }
  return pages;
}

// Pages of one EMD entry (an attire's PACH); `kids` gets its children.
uint32_t EntryPages(const svrfmt::Bytes& entry, std::vector<svrfmt::PachEntry>* kids = nullptr) {
  std::vector<svrfmt::PachEntry> k;
  if (!svrfmt::PachRead(svrfmt::Unpack(entry), k)) return 0;
  uint32_t pages = 0;
  for (const auto& c : k) pages += JboyPages(svrfmt::Unpack(c.data));
  if (kids) *kids = std::move(k);
  return pages;
}

// The bones' matrices an attire's parts take in the person's heap of a match (29-34, ring_rules.cpp): 260 bytes a bone and part.
// The heap holds 600 KB, the rest comes from the fallback memory (192 MB for the whole match, six people's models in it too).
// The game's own take up to 95 KB, WWE 2K24's Seth Rollins 210. Over the limit the attire is left out, with a line at the start.
constexpr uint32_t kBoneBytesMax = 2u << 20;
uint32_t BoneBytes(const std::vector<svrfmt::PachEntry>& kids) {
  uint64_t bytes = 0;
  for (const auto& c : kids)
    if (const svrfmt::Bytes d = svrfmt::Unpack(c.data); d.size() >= 0x48 && !std::memcmp(d.data(), "JBOY", 4))
      bytes += uint64_t(Rd32(&d[0x20])) * 260;
  return uint32_t(std::min<uint64_t>(bytes, 0xFFFFFFFFu));
}

// Keeps a model pac's attires (kind 2 entries) within the budget: blood
// overlays left out where needed. -> false: an attire still doesn't fit.
// `notes` gets what was done.
bool FitModelBudget(svrfmt::Bytes& pac, std::string& notes) {
  // (blood overlays first, made where missing (blood.h) - then left out like the model's own where over)
  {
    std::string blood;
    if (svr2011::GiveBlood(pac, g_game, blood)) notes += " blood overlays:" + blood;
  }
  svrfmt::Epac e;
  if (!svrfmt::EpacRead(pac, e)) return true;  // (not readable here: left to the game)
  bool changed = false, fits = true;
  for (auto& g : e.groups) {
    if (g.type != "EMD ") continue;
    for (auto& en : g.entries) {
      if (en.name.size() < 8 || en.name[7] != '2') continue;
      std::vector<svrfmt::PachEntry> kids;
      uint32_t pages = EntryPages(en.data, &kids);
      const uint32_t before = pages;
      for (uint32_t drop : {0x7532u, 0x7531u, 0x7530u}) {
        if (pages <= svr2011::ModelPageLimit()) break;
        const auto it = std::find_if(kids.begin(), kids.end(), [&](const svrfmt::PachEntry& c) { return c.id == drop; });
        if (it == kids.end()) continue;
        pages -= JboyPages(svrfmt::Unpack(it->data));
        kids.erase(it);
        en.data = svrfmt::PachWrite(kids);
        changed = true;
      }
      if (pages != before)
        notes += " attire " + std::to_string((en.name[6] - '0') + 1) + ": " + std::to_string(before) + " -> " +
                 std::to_string(pages) + " pages (blood overlays left out);";
      if (pages > svr2011::ModelPageLimit()) {
        fits = false;
        notes += " attire " + std::to_string((en.name[6] - '0') + 1) + ": " + std::to_string(pages) + " pages;";
      }
      if (const uint32_t bones = BoneBytes(kids); bones > kBoneBytesMax) {
        fits = false;
        notes += " attire " + std::to_string((en.name[6] - '0') + 1) + ": its bones take " + std::to_string(bones / 1024) +
                 " KB (" + std::to_string(kBoneBytesMax / 1024) + " at most);";
      }
    }
  }
  if (changed) pac = svrfmt::EpacWrite(e);
  return fits;
}

void LoadMods() {
  FingerprintSelfCheck();  // (an error line if the formula changed: every test run counts it)
  if (svr2011::NoMods()) return;  // (Start Without Mods: no_mods.h)
  std::error_code ec;
  const fs::path dir = g_game / "Mods" / "Superstars";
  if (!fs::is_directory(dir, ec)) return;
  if (FILE* t = std::fopen((dir / "limit.txt").string().c_str(), "wb")) {  // (the launcher's count: Mods tab)
    // (big_roster: the ids past 322 too - it said 137 and the launchers marked the mods past it "NOT IN GAME",
    // report 26ad41)
    const unsigned high = svr2011::BigRosterOn() ? svr2011::kLastHighId - svr2011::kFirstHighId + 1 : 0;
    std::fprintf(t, "%u\n", unsigned(std::size(kPool)) + high);
    std::fclose(t);
  }
  std::vector<fs::path> folders;
  for (const auto& e : fs::directory_iterator(dir, ec))
    if (svr2011::IsModOn(e) && fs::exists(e.path() / "ch.pac", ec))
      folders.push_back(e.path());
  std::sort(folders.begin(), folders.end());
  // (then the mods fetched from a session's host, this run only: RESTART AND REJOIN - mod_transfer.h)
  std::vector<std::pair<fs::path, bool>> sources;
  for (const auto& f : folders) sources.push_back({f, false});
  const fs::path overlay = g_game / "Mods" / "SuperstarOverlay";
  const fs::path online_overlay = overlay / "online";  // (smods:\online\..., cleared at every start)
  fs::remove_all(online_overlay, ec);
  if (svr2011::OnlineModsLoad()) {
    std::vector<fs::path> fetched;
    for (const auto& e : fs::directory_iterator(svr2011::OnlineModsRoot() / "Superstars", ec))
      if (svr2011::IsModFolder(e) && fs::exists(e.path() / "ch.pac", ec)) fetched.push_back(e.path());
    std::sort(fetched.begin(), fetched.end());
    for (const auto& f : fetched) sources.push_back({f, true});
    if (!fetched.empty()) fs::create_directories(online_overlay, ec);
  }
  fs::create_directories(overlay, ec);
  auto slots = ReadSlots(dir / "slots.txt");
  bool slots_changed = false;
  auto keys = ReadKeys(dir / "keys.txt");
  bool keys_changed = false;
  std::set<uint32_t> keys_taken;  // (this run's, the fetched mods' too)
  for (const auto& k : keys) keys_taken.insert(k.second);
  auto key_of = [&](const std::string& folder, bool temp) -> uint32_t {
    if (!temp)
      for (const auto& k : keys)
        if (k.first == folder) return k.second;
    for (uint32_t k = kFirstKey; k <= kLastKey; ++k) {
      if (k == kNobodyId || keys_taken.count(k)) continue;  // (512: see sub_828B8190's hook)
      keys_taken.insert(k);
      if (!temp) keys.push_back({folder, k}), keys_changed = true;  // (a fetched mod's: this run only)
      return k;
    }
    return 0;
  };
  std::vector<std::string> left_out;  // (over the limit: Mods/Superstars/left_out.txt, for the launcher)
  auto slot_of = [&](const std::string& folder) -> uint32_t {
    for (const auto& s : slots)
      if (s.first == folder) return s.second;
    for (uint32_t id : kPool) {
      bool taken = false;
      for (const auto& s : slots) taken |= s.second == id;
      if (taken) continue;
      slots.push_back({folder, id});
      slots_changed = true;
      return id;
    }
    // (big_roster: the pool taken - ids past the game's 322, entries past its 242)
    if (svr2011::BigRosterOn())
      for (uint32_t id = svr2011::kFirstHighId; id <= svr2011::kLastHighId; ++id) {
        bool taken = false;
        for (const auto& s : slots) taken |= s.second == id;
        if (taken) continue;
        slots.push_back({folder, id});
        slots_changed = true;
        return id;
      }
    // All ids taken: one held by a mod whose folder is gone (removed by hand,
    // or by an older launcher that left its line) or switched off ("disabled":
    // the player's way to choose which mods play when there are more than
    // ids) is given to this one. Only then - a mod moved out for a while and
    // back keeps its id (and the edits saves hold for it) while there is room.
    // Mods are taken in folder order, those holding an id first in effect (an
    // id never moves from a mod that's on), so who waits is the same each start.
    for (auto& s : slots) {
      std::error_code e;
      const fs::path held = dir / fs::path(s.first);  // (folder names as written: ANSI code page)
      const bool gone = !fs::exists(held / "ch.pac", e), off = fs::exists(held / "disabled", e);
      if (!gone && !off) continue;
      REXLOG_INFO("[svr2011] superstar mods: id {} of {} (its folder is {}) goes to {}", s.second, s.first,
                  gone ? "gone" : "switched off", folder);
      s.first = folder;
      slots_changed = true;
      return s.second;
    }
    return 0;
  };
  // (a fetched mod's id: a free one of the pool - none the player's slots hold, so a player's mod never meets
  // its edits; this run only, never written)
  std::set<uint32_t> temp_taken;
  auto temp_slot = [&]() -> uint32_t {
    for (uint32_t id : kPool) {
      bool taken = temp_taken.count(id) != 0;
      for (const auto& s : slots) taken |= s.second == id;
      if (taken) continue;
      temp_taken.insert(id);
      return id;
    }
    return 0;
  };
  svr2011::StartupStep("Installing superstar mods", int(sources.size()));  // (startup_pump.h: the loading bar)
  int source_at = 0;
  for (const auto& [f, temp] : sources) {
    svr2011::KeepWindowAlive();  // (startup_pump.h)
    svr2011::StartupItem(++source_at, f.filename().string());
    const fs::path& ov = temp ? online_overlay : overlay;
    const std::string guest = temp ? "smods:\\online\\" : "smods:\\";
    Mod m;
    m.folder = f.filename().string();
    m.dir = f, m.temp = temp;
    if (temp) {
      m.folder = m.folder.substr(0, m.folder.rfind('@'));
      if (std::any_of(g_mods.begin(), g_mods.end(), [&](const Mod& o) { return o.folder == m.folder; })) {
        REXLOG_INFO("[svr2011] superstar mods: {} fetched from the host, but this game has its own - its own plays",
                    m.folder);
        continue;
      }
    }
    m.name = m.short_name = m.folder;
    std::string song, movie, moves;
    int stock_movie = 0;  // titantron=<id>: one of the game's own entrance movies (movies\titantron\<id>.bik)
    float song_gain = 0.0f;  // theme_gain=<dB>: the theme's level (-20..+6, the Mod Maker's loudness match)
    std::string attires[4];  // attire<N>= (1-4): another pac's first attire as attire N
    if (FILE* t = std::fopen((f / "manifest.txt").string().c_str(), "rb")) {
      char line[512];
      while (std::fgets(line, sizeof line, t)) {
        std::string l = line;
        while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
        if (l.rfind("name=", 0) == 0) {
          m.name = l.substr(5);
          svr2011::StartupItem(source_at, m.name);  // (the mod's own name, not its folder's)
        }
        if (l.rfind("short=", 0) == 0) m.short_name = l.substr(6);
        if (l.rfind("base=", 0) == 0) m.base = uint32_t(std::atoi(l.c_str() + 5));
        if (l.rfind("song=", 0) == 0) song = l.substr(5);
        if (l.rfind("theme_gain=", 0) == 0) song_gain = std::clamp(float(std::atof(l.c_str() + 11)), -20.0f, 6.0f);
        if (l.rfind("call_gain=", 0) == 0) m.call_gain = std::clamp(float(std::atof(l.c_str() + 10)), -20.0f, 12.0f);
        if (l.rfind("renumbered=", 0) == 0) {
          std::istringstream in(l.substr(11));
          for (std::string t; in >> t;)
            if (const size_t g = t.find('>'); g != std::string::npos) {
              const int from = std::atoi(t.c_str()), to = std::atoi(t.c_str() + g + 1);
              if (from > 0 && from < 0x8000 && to > 0 && to < 0x8000) m.renumbered[uint16_t(from)] = uint16_t(to);
            }
        }
        if (l.rfind("movie=", 0) == 0) movie = l.substr(6);
        if (l.rfind("voice=", 0) == 0 && l.size() > 6) m.voice = f / l.substr(6);
        if (l.rfind("loading=", 0) == 0 && l.size() > 8) m.loading = f / l.substr(8);
        if (l.rfind("style=", 0) == 0) m.styled = true;
        if (l.rfind("ratings=", 0) == 0) {
          const char* q = l.c_str() + 8;
          for (int k = 0; k < 7 && *q; ++k) {
            m.ratings[k] = std::clamp(std::atoi(q), 1, 99);
            while (*q && *q != ',') ++q;
            if (*q == ',') ++q;
          }
        }
        if (l.rfind("attire", 0) == 0 && l.size() > 8 && l[6] >= '1' && l[6] <= '4' && l[7] == '=')
          attires[l[6] - '1'] = l.substr(8);
        if (l.rfind("attire", 0) == 0 && l.size() > 12 && l[6] >= '1' && l[6] <= '4' && !l.compare(7, 6, "_name="))
          m.attire_names[l[6] - '1'] = l.substr(13);
        if (l.rfind("call=", 0) == 0 && l.size() > 5 && std::isdigit(uint8_t(l[5])))
          m.call = std::clamp(std::atoi(l.c_str() + 5), 0, 83);
        if (l.rfind("hometown=", 0) == 0) {
          std::string* to = &m.hometown_city;
          for (char c : l.substr(9)) {
            if (c == ',') to = &m.hometown_state;
            else if (std::isalnum(uint8_t(c)) && to->size() < 40) to->push_back(char(std::toupper(uint8_t(c))));
          }
        }
        if (l.rfind("announcer=", 0) == 0) {
          for (char c : l.substr(10))
            if (std::isalnum(uint8_t(c)) && m.announcer.size() < 24) m.announcer.push_back(char(std::toupper(uint8_t(c))));
        }
        if (l.rfind("height=", 0) == 0) {
          const double h = std::atof(l.c_str() + 7);
          if (h > 0) m.height = std::clamp(h, 0.80, 1.25);
        }
        if (l.rfind("pose=", 0) == 0) m.pose = uint32_t(std::clamp(std::atoi(l.c_str() + 5), 0, 65535));
        if (l.rfind("entrance=", 0) == 0) m.entrance = std::clamp(std::atoi(l.c_str() + 9), 0, 65535);
        if (l.rfind("victory=", 0) == 0) m.victory = std::clamp(std::atoi(l.c_str() + 8), 0, 65535);
        if (l.rfind("victory_song=", 0) == 0 && l.size() > 13 && fs::exists(f / fs::u8path(l.substr(13)), ec))
          m.victory_song = f / fs::u8path(l.substr(13));
        if (l.rfind("victory_gain=", 0) == 0) m.victory_gain = std::clamp(float(std::atof(l.c_str() + 13)), -20.0f, 6.0f);
        if (l.rfind("cae=", 0) == 0) {  // (a created entrance's block: CaeParts)
          std::ifstream in(f / fs::u8path(l.substr(4)), std::ios::binary);
          std::vector<uint8_t> b((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
          if (b.size() == kCaeSize) m.cae = std::move(b), m.cae_hash = CaeHash(m.cae.data());
          else REXLOG_WARN("[svr2011] superstar mods: {}: cae={} is not a {}-byte entrance block ({} bytes): left out", m.folder,
                           l.substr(4), kCaeSize, b.size());
        }
        if (l.rfind("titantron=", 0) == 0) stock_movie = std::atoi(l.c_str() + 10);
        if (l.rfind("music=", 0) == 0) {  // (1-253: the game's own themes; 254 is the user playlist, 255 none)
          const int v = std::atoi(l.c_str() + 6);
          if (v >= 1 && v <= 253) m.music = v;
        }
        if (l.rfind("attire", 0) == 0 && l.size() > 17 && l[6] >= '1' && l[6] <= '4' && !l.compare(7, 10, "_entrance="))
          m.attire_entrance[l[6] - '1'] = std::clamp(std::atoi(l.c_str() + 17), 0, 65535);
        if (l.rfind("attire", 0) == 0 && l.size() > 14 && l[6] >= '1' && l[6] <= '4' && !l.compare(7, 7, "_music=")) {
          const int v = std::atoi(l.c_str() + 14);  // (1-253: the game's own themes)
          if (v >= 1 && v <= 253) m.attire_music[l[6] - '1'] = v;
        }
        if (l.rfind("attire", 0) == 0 && l.size() > 18 && l[6] >= '1' && l[6] <= '4' && !l.compare(7, 11, "_titantron=")) {
          const int v = std::atoi(l.c_str() + 18);  // (movies/titantron/<v>.bik, as titantron=)
          char name[16];
          std::snprintf(name, sizeof name, "%03d.bik", v);
          std::error_code te;
          if (v > 0 && v < 1000 && fs::exists(rex::filesystem::GetExecutableFolder() / "movies" / "titantron" / name, te))
            m.attire_titantron[l[6] - '1'] = v;
          else
            REXLOG_WARN("[svr2011] superstar mods: {}: {} - the game has no such titantron: the attire's usual plays", f.string(), l);
        }
        if (l.rfind("abilities=", 0) == 0) {
          for (const char* q = l.c_str() + 10; *q && m.abilities.size() < 8;) {
            if (const int a = std::atoi(q); a > 0 && a < 256) m.abilities.push_back(uint8_t(a));
            while (*q && *q != ',') ++q;
            if (*q == ',') ++q;
          }
        }
        if (l.rfind("moves=", 0) == 0 && l.size() > 6) moves = l.substr(6);
        if (l.rfind("version=", 0) == 0) m.version = l.substr(8);  // (per-mod saves: written in its file)
      }
      std::fclose(t);
    }
    if (m.base < 100 || m.base > 321) {
      REXLOG_WARN("[svr2011] superstar mods: {} has no base= character (100-321)", m.folder);
      svr2011::StartupFailed(m.name, "its manifest names no superstar to build on (base=) - left out");
      continue;
    }
    if (!m.voice.empty() && !fs::exists(m.voice, ec)) m.voice.clear();
    if (!moves.empty())
      if (FILE* t = std::fopen((f / moves).string().c_str(), "rb")) {
        char line[256];
        while (std::fgets(line, sizeof line, t)) {
          char* eq = std::strchr(line, '=');
          if (line[0] == '#' || !eq) continue;
          const long off = std::strtol(line, nullptr, 0), id = std::strtol(eq + 1, nullptr, 0);
          if (off >= 0 && off < 0x1C0 && !(off & 1) && id > 0 && id < 65536) {
            // (its own pack's move that shares its id with another pack's: the id it plays on - move_packs.h. An id
            // that isn't its own pack's means whoever holds it, as ever; said once, the mod may have meant the other)
            const uint16_t plays = svr2011::MovedMoveId("Superstars", m.folder, uint16_t(id));
            if (plays == id)
              if (const std::string note = svr2011::SharedMoveNote(uint16_t(id)); !note.empty())
                REXLOG_WARN("[svr2011] superstar mods: {}: its moves list names move {}, an id two packs shared ({}) - it "
                            "plays the first's", m.folder, id, note);
            m.moves.push_back({uint16_t(off), plays});
            if (plays != id) m.moved_slots.push_back({uint16_t(off), uint16_t(id), plays});
          }
        }
        std::fclose(t);
      }
    if (m.styled && m.call < 0) m.call = 77;  // (The Superstar: never the template's name)
    {
      std::vector<fs::path> signs;
      for (int k = 1; k <= 4; ++k)
        if (fs::exists(f / ("sign" + std::to_string(k) + ".dds"), ec))
          signs.push_back(f / ("sign" + std::to_string(k) + ".dds"));
      m.signs = uint32_t(signs.size());
      // (added below, once the mod has its id)
      m.sign_files = std::move(signs);
    }
    if (!temp) InstallMedia(m, f, song, movie, song_gain);  // (a fetched mod's theme / movie: not copied in)
    // A titantron of the game's own (Mod Maker "A game titantron...", suggestion bd4b80): its movie id, when the mod
    // has no movie file of its own and the game has that movie - nothing to copy, so a fetched mod gets it too.
    if (!m.movie && stock_movie > 0 && stock_movie < 1000) {
      char name[16];
      std::snprintf(name, sizeof name, "%03d.bik", stock_movie);
      std::error_code te;
      if (fs::exists(rex::filesystem::GetExecutableFolder() / "movies" / "titantron" / name, te)) {
        m.movie = stock_movie;
        REXLOG_INFO("[svr2011] superstar mods: {}: the game's titantron {}", m.name, stock_movie);
      } else {
        REXLOG_WARN("[svr2011] superstar mods: {}: titantron={} - the game has no movies/titantron/{}: the base's plays", m.name,
                    stock_movie, name);
      }
    }
    ReadApplied(m, f);
    m.slot = temp ? temp_slot() : slot_of(m.folder);
    // Test aid SVR2011_TEST_SLOT_SWAP=<folder>,<folder>: those two mods take each other's ids this run (slots.txt
    // unchanged) - another PC's numbering for online tests (svrtest lan --join-env)
    if (const char* sw = std::getenv("SVR2011_TEST_SLOT_SWAP"); sw && !temp && m.slot) {
      const std::string s = sw;
      const size_t comma = s.find(',');
      if (comma != std::string::npos) {
        const std::string a = s.substr(0, comma), other = m.folder == a ? s.substr(comma + 1) : a;
        if (m.folder == a || m.folder == s.substr(comma + 1)) {
          m.slot = slot_of(other);
          REXLOG_INFO("[svr2011] superstar mods: test - {} takes {}'s id {} (SVR2011_TEST_SLOT_SWAP)", m.folder, other, m.slot);
        }
      }
    }
    if (!m.slot) {
      REXLOG_WARN("[svr2011] superstar mods: only {} fit, {} left out (switch another mod off to make room)",
                  std::size(kPool), m.folder);
      svr2011::StartupFailed(m.name, "no superstar slot left - switch another superstar mod off to make room");
      if (!temp) left_out.push_back(m.folder);
      continue;
    }
    if (m.slot >= svr2011::kFirstHighId &&
        svr2011::BigRosterGiveIndex(g_memory->virtual_membase(), m.slot, m.base) >= svr2011::kMaxIndices) {
      REXLOG_WARN("[svr2011] superstar mods: big roster - no table entry left for {} (id {}) - left out", m.folder,
                  m.slot);
      svr2011::StartupFailed(m.name, "no roster place left - switch another superstar mod off to make room");
      if (!temp) left_out.push_back(m.folder);
      continue;
    }
    m.key = key_of(m.folder, temp);
    if (!m.key) {
      REXLOG_WARN("[svr2011] superstar mods: no key left for {} ({} at most) - left out", m.folder, kLastKey - kFirstKey + 1);
      svr2011::StartupFailed(m.name, "no mod number left - remove a superstar mod you no longer use");
      if (!temp) left_out.push_back(m.folder);
      continue;
    }
    if (!temp) {  // (attire mods made for this superstar mod: its next free attires - AttiresForMod)
      const uint32_t own = AnyAttireMask(f / "ch.pac");
      for (const ModAttire& am : AttiresForMod(m.folder)) {
        int n = 1;
        while (n < 4 && ((own >> n & 1) || !attires[n].empty())) ++n;
        if (n >= 4) {
          REXLOG_WARN("[svr2011] attire mods: {} -> superstar mod {}: it has 4 attires already - left out", am.folder,
                      m.folder);
          continue;
        }
        { const auto u = am.model.u8string(); attires[n].assign(reinterpret_cast<const char*>(u.data()), u.size()); }  // (absolute: f / it is it)
        if (!am.name.empty()) m.attire_names[n] = am.name;
        if (am.entrance > 0) m.attire_entrance[n] = am.entrance;
        REXLOG_INFO("[svr2011] attire mods: {} -> superstar mod {} attire {} ({})", am.folder, m.folder, n + 1, am.name);
      }
    }
    char nm[32];
    uint32_t drop = 0;
    for (int a = 0; a < 4; ++a)
      if (!attires[a].empty() && fs::exists(f / fs::u8path(attires[a]), ec)) drop |= 1u << a;
    std::snprintf(nm, sizeof nm, "ch%03u.pac", m.key);
    if (!Current(ov / nm, {f / "ch.pac", f / "manifest.txt"})) {
      svrfmt::Bytes ch;
      if (!svrfmt::ReadFile((f / "ch.pac").string(), ch)) {
        REXLOG_WARN("[svr2011] superstar mods: {}: ch.pac is not a character model pac (EPK8 with EMD models)", m.folder);
        svr2011::StartupFailed(m.name, "its model file (ch.pac) can't be read - left out");
        continue;
      }
      std::string notes;
      if (!FitModelBudget(ch, notes)) {
        REXLOG_WARN("[svr2011] superstar mods: {}: model over the match's 768 KB per-wrestler budget ({} pages "
                    "at most):{} - left out, it would crash the match load (tools/model_budget.py)",
                    m.folder, svr2011::ModelPageLimit(), notes);
        svr2011::StartupFailed(m.name, "its model is too big for a match - left out");
        left_out.push_back(m.folder);
        continue;
      }
      if (!notes.empty()) REXLOG_INFO("[svr2011] superstar mods: {}: model:{}", m.folder, notes);
      if (!RenameModel(ch, m.key, -1, 0, drop) || !svrfmt::WriteFile((ov / nm).string(), ch)) {
        REXLOG_WARN("[svr2011] superstar mods: {}: ch.pac is not a character model pac (EPK8 with EMD models)", m.folder);
        svr2011::StartupFailed(m.name, "its model file (ch.pac) is not a superstar model, or its copy can't be written - left out");
        continue;
      }
      MarkCurrent(ov / nm, {f / "ch.pac", f / "manifest.txt"});
    }
    m.ch_guest = guest + nm;
    for (int a = 0; a < 4; ++a) {
      if (!(drop >> a & 1)) continue;
      char an[32];
      std::snprintf(an, sizeof an, "ch%03u_a%d.pac", m.key, a + 1);
      const fs::path src = f / fs::u8path(attires[a]);
      if (!Current(ov / an, {src, f / "manifest.txt"})) {
        svrfmt::Bytes d;
        std::string notes;
        if (svrfmt::ReadFile(src.string(), d) && !FitModelBudget(d, notes)) {
          REXLOG_WARN("[svr2011] superstar mods: {}: {} is over the match's 768 KB per-wrestler budget:{} - attire left out",
                      m.folder, attires[a], notes);
          continue;
        }
        if (d.empty() || !RenameModel(d, m.key, 0, a) || !svrfmt::WriteFile((ov / an).string(), d)) {
          REXLOG_WARN("[svr2011] superstar mods: {}: {} is not a character model pac", m.folder, attires[a]);
          continue;
        }
        MarkCurrent(ov / an, {src, f / "manifest.txt"});
      }
      m.attire_guests.push_back(guest + an);
    }
    {  // the attires its models give (contiguous from 1)
      uint32_t mask = 0;
      std::vector<fs::path> pacs = {ov / nm};  // (nm: chNNN.pac still)
      for (int a = 0; a < 4; ++a)
        if (drop >> a & 1) {
          char an[32];
          std::snprintf(an, sizeof an, "ch%03u_a%d.pac", m.key, a + 1);
          pacs.push_back(ov / an);
        }
      for (const auto& pp : pacs) mask |= AttireMask(pp, m.key);
      m.attires = 1;
      while (m.attires < 4 && (mask >> m.attires & 1)) ++m.attires;
    }
    std::snprintf(nm, sizeof nm, "ssf%03u.pac", m.key);
    // (the renders depend on base=: rebuilt with the manifest)
    const std::vector<fs::path> render_srcs = {f / "manifest.txt", f / "render.dds", f / "render_small.dds",
                                               f / "render_full.dds"};
    if (Current(ov / nm, render_srcs) ||
        (BuildRenders(ov / nm, m.base, m.key, f, m.styled) && (MarkCurrent(ov / nm, render_srcs), true)))
      m.ssf_guest = guest + nm;
    else
      REXLOG_WARN("[svr2011] superstar mods: {}: base {} has no select render (not a playable superstar)", m.folder,
                  m.base);
    if (m.signs) svr2011::AddCharacterSigns(svr2011::ModSignBase(m.key), m.sign_files);
    REXLOG_INFO("[svr2011] superstar mods: {} as id {} (from {}, key {}){}", m.name, m.slot, m.base, m.key,
                temp ? " - fetched from the session's host, this run only" : "");
    m.fingerprint = Fingerprint(m);
    m.fingerprint_old = Fingerprint(m, true);
    m.fingerprint_227 = Fingerprint(m, false, true);
    if (std::getenv("SVR2011_TEST_SLOT_LOG"))  // (test aid: marks for a test save are written by hand from these)
      REXLOG_INFO("[svr2011] superstar mods: test - {} fingerprint {:08X} (2.2.4's {:08X}, 2.2.7's {:08X})", m.folder,
                  m.fingerprint, m.fingerprint_old, m.fingerprint_227);
    if (!m.victory_song.empty()) svr2011::SetVictoryTrack(m.slot, m.victory_song, m.victory_gain);
    g_mods.push_back(std::move(m));
  }
  {  // the mods left out at this start, one folder a line (none: no file)
    const fs::path lo = dir / "left_out.txt";
    if (left_out.empty()) {
      fs::remove(lo, ec);
    } else if (FILE* t = std::fopen(lo.string().c_str(), "wb")) {
      for (const auto& f : left_out) std::fprintf(t, "%s\n", f.c_str());
      std::fclose(t);
    }
  }
  {  // (the overlay files of before the keys - named and stamped with a pool id: nothing mounts them now)
    for (const auto& e : fs::directory_iterator(overlay, ec)) {
      const std::string n = e.path().filename().string();
      unsigned id = 0;
      char rest[32] = {};
      if ((std::sscanf(n.c_str(), "ch%3u%31s", &id, rest) == 2 || std::sscanf(n.c_str(), "ssf%3u%31s", &id, rest) == 2) &&
          id < kFirstKey && std::find(std::begin(kPool), std::end(kPool), id) != std::end(kPool) &&
          (!std::strncmp(rest, ".pac", 4) || !std::strncmp(rest, "_a", 2)))
        fs::remove(e.path(), ec);
    }
  }
  if (keys_changed)
    if (FILE* t = std::fopen((dir / "keys.txt").string().c_str(), "wb")) {
      for (const auto& k : keys) std::fprintf(t, "%s\t%u\n", k.first.c_str(), k.second);
      std::fclose(t);
    }
  if (slots_changed) {
    if (FILE* t = std::fopen((dir / "slots.txt").string().c_str(), "wb")) {
      for (const auto& s : slots) std::fprintf(t, "%s\t%u\n", s.first.c_str(), s.second);
      std::fclose(t);
    }
  }
}

const Mod* ModOf(uint32_t id);

// ---- Attire mods (D6): another attire for a stock superstar.
// <game>/Mods/Attires/<folder>/manifest.txt: type=attire, superstar=<id>,
// attire=<1-4>|new, name=, model=<a ch pac: its first attire is used>,
// entrance= (optional). The model pac's first attire is copied to the overlay
// with the superstar's id and the attire's digit in its EMD names
// (ch<id>_x<N>.pac), mounted with the other overlay pacs; the game finds
// models by entry name. "new" takes the first attire the superstar's own pac
// doesn't have. Four attires at most; of two mods on one attire the first
// folder (A-Z) keeps it and the other takes a free attire (LoadAttireMods; the
// launchers move it for good in its manifest). The count and the {name, unlock} pair answer for it
// (sub_828C4140 / sub_828C4060 below).
struct AttireMod {
  std::string folder, name;
  uint32_t id = 0, attire = 0;  // attire: 0-3 (the digit)
  int entrance = -1;
  int victory = -1;  // (victory=: VictoryOfWinner)
};
std::vector<AttireMod> g_attire_mods;
std::unordered_map<uint32_t, uint32_t> g_attire_pairs;  // id -> guest 4 x {name string id, unlock}
std::unordered_map<uint32_t, uint32_t> g_attire_own;    // id -> attires its own pac has (bit mask)
std::set<uint32_t> g_attire_gear;                         // ids with entrance gear models (ExtraKinds): no new attires
constexpr uint32_t kAttireModNameIds = 0xB400;           // string ids for attire mods' names
std::unordered_map<uint32_t, uint32_t> g_attire_disc;   // id -> attires the game's pac\ch\chNNN.pac has

// The installed DLC packages (PrepareAttirePacks: <user data>\0000000000000000\<title>\00000002, unpacked by
// dlc.cpp, only read) and their character model pacs: <pkg>\pac\ch\ch<id>_dlcNN.pac - the DLC superstars' own
// (ids 51-58: Vol. 2 ch51-56, Vol. 3 ch57 / ch58) and extra attires for disc superstars (Vol. 2 ch145 / ch178,
// Vol. 3 ch131 / ch279). The game finds every attire by its entry name in whatever pac is mounted, so these
// count as the superstar's own attires too.
fs::path g_attire_dlc;
const std::vector<std::pair<uint32_t, fs::path>>& DlcCharacterPacs() {
  static std::vector<std::pair<uint32_t, fs::path>> pacs;
  static bool listed = false;
  if (listed || g_attire_dlc.empty()) return pacs;
  listed = true;
  std::error_code ec;
  for (const auto& pkg : fs::directory_iterator(g_attire_dlc, ec))
    for (const auto& e : fs::directory_iterator(pkg.path() / "pac" / "ch", ec)) {
      const std::string n = e.path().filename().string();
      unsigned id = 0, nn = 0;
      char tail[8] = {};
      if (std::sscanf(n.c_str(), "ch%u_dlc%u.%3s", &id, &nn, tail) == 3 && std::string(tail) == "pac" && id &&
          id < 1000)
        pacs.push_back({id, e.path()});
    }
  std::sort(pacs.begin(), pacs.end());
  return pacs;
}
// A DLC superstar: no pac of the game's own (ids below 100), a model pac in an installed DLC package.
bool DlcSuperstar(uint32_t id) {
  if (id >= 100) return false;
  for (const auto& p : DlcCharacterPacs())
    if (p.first == id) return true;
  return false;
}
// Which attires superstar `id` has (bit mask): the game's pac and the DLC's; gear: ExtraKinds of any of them.
uint32_t OwnAttires(uint32_t id, bool* gear = nullptr) {
  char stock[32];
  std::snprintf(stock, sizeof stock, "ch%03u.pac", id);
  const fs::path disc = g_game / "pac" / "ch" / stock;
  uint32_t mask = id >= 100 ? AttireMask(disc, id) : 0;
  bool g = id >= 100 && ExtraKinds(disc, id);
  g_attire_disc[id] = mask;
  for (const auto& p : DlcCharacterPacs())
    if (p.first == id) {
      mask |= AttireMask(p.second, id);
      g = g || ExtraKinds(p.second, id);
    }
  if (gear) *gear = g;
  return mask;
}

// Attire mods with no model (Simple entrance porting: "a superstar in the game"): only an entrance for one of the
// superstar's own attires - not an attire of their own (no name, no slot of the attire rule); the first folder
// (A-Z) for an attire keeps it. (id, attire digit) -> entrance.
std::map<std::pair<uint32_t, uint32_t>, int> g_attire_entrance_only;
std::map<std::pair<uint32_t, uint32_t>, int> g_attire_victory_only;  // (the same for victory=)

const AttireMod* AttireModOf(uint32_t id, uint32_t attire) {
  for (const auto& a : g_attire_mods)
    if (a.id == id && a.attire == attire) return &a;
  return nullptr;
}

void LoadAttireMods() {
  if (svr2011::NoMods()) return;  // (Start Without Mods: no_mods.h)
  std::error_code ec;
  const fs::path dir = g_game / "Mods" / "Attires";
  const fs::path overlay = g_game / "Mods" / "SuperstarOverlay";
  if (!fs::is_directory(dir, ec)) return;
  std::vector<fs::path> folders;
  for (const auto& e : fs::directory_iterator(dir, ec))
    if (svr2011::IsModOn(e) && fs::exists(e.path() / "manifest.txt", ec))
      folders.push_back(e.path());
  std::sort(folders.begin(), folders.end());
  fs::create_directories(overlay, ec);
  struct Pending {
    AttireMod a;
    fs::path folder;
    std::string model, which;
    int asked = 0;  // attire=<1-4> it asked for (0: new)
  };
  std::vector<Pending> pending;
  for (const auto& f : folders) {
    Pending p;
    p.folder = f;
    p.model = "attire.pac";
    p.a.folder = f.filename().string();
    std::string type;
    if (FILE* t = std::fopen((f / "manifest.txt").string().c_str(), "rb")) {
      char line[512];
      while (std::fgets(line, sizeof line, t)) {
        std::string l(line);
        while (!l.empty() && (l.back() == '\n' || l.back() == '\r' || l.back() == ' ')) l.pop_back();
        const size_t eq = l.find('=');
        if (eq == std::string::npos || l[0] == '#') continue;
        const std::string k = l.substr(0, eq), v = l.substr(eq + 1);
        if (k == "type") type = v;
        else if (k == "superstar") p.a.id = uint32_t(std::atoi(v.c_str()));
        else if (k == "attire") p.which = v;
        else if (k == "name") p.a.name = v.substr(0, 31);
        else if (k == "model") p.model = v;
        else if (k == "entrance") p.a.entrance = std::clamp(std::atoi(v.c_str()), 0, 65535);
        else if (k == "victory") p.a.victory = std::clamp(std::atoi(v.c_str()), 0, 65535);
      }
      std::fclose(t);
    }
    if (type != "attire") continue;
    if (std::string star; [&] {  // (superstar=mod:<folder>: a superstar mod's attire - AttiresForMod, not here)
          FILE* t = std::fopen((f / "manifest.txt").string().c_str(), "rb");
          if (!t) return false;
          char line[512];
          while (std::fgets(line, sizeof line, t))
            if (!std::strncmp(line, "superstar=mod:", 14)) star = line;
          std::fclose(t);
          return !star.empty();
        }())
      continue;
    if (((p.a.id < 100 || p.a.id > 321) && !DlcSuperstar(p.a.id)) || ModOf(p.a.id)) {
      REXLOG_WARN("[svr2011] attire mods: {}: superstar={} is not a stock or installed DLC superstar (a superstar mod "
                  "takes attireN= in its own manifest)", p.a.folder, p.a.id);
      continue;
    }
    if (p.which != "new") {
      p.asked = std::atoi(p.which.c_str());
      if (p.asked < 1 || p.asked > 4) {
        REXLOG_WARN("[svr2011] attire mods: {}: attire={} (1-4 or new)", p.a.folder, p.which);
        continue;
      }
    }
    if (!fs::exists(f / p.model, ec)) {  // (no model: an entrance / victory for one of the superstar's own attires, or nothing)
      if (p.asked && p.a.victory > 0 &&
          g_attire_victory_only.emplace(std::make_pair(p.a.id, uint32_t(p.asked - 1)), p.a.victory).second)
        REXLOG_INFO("[svr2011] attire mods: {} -> superstar {} attire {}: victory {} (no model of its own)", p.a.folder,
                    p.a.id, p.asked, p.a.victory);
      if (p.asked && p.a.entrance > 0) {
        if (g_attire_entrance_only.emplace(std::make_pair(p.a.id, uint32_t(p.asked - 1)), p.a.entrance).second)
          REXLOG_INFO("[svr2011] attire mods: {} -> superstar {} attire {}: entrance {} (no model of its own)", p.a.folder,
                      p.a.id, p.asked, p.a.entrance);
        else
          REXLOG_WARN("[svr2011] attire mods: {}: superstar {} attire {} has an entrance from another mod already - left out",
                      p.a.folder, p.a.id, p.asked);
      } else if (!p.asked || p.a.victory <= 0) {
        REXLOG_WARN("[svr2011] attire mods: {}: no {} (and no entrance= for attire 1-4) - left out", p.a.folder, p.model);
      }
      continue;
    }
    if (!g_attire_own.count(p.a.id)) {
      bool gear = false;
      g_attire_own[p.a.id] = OwnAttires(p.a.id, &gear);
      if (gear) g_attire_gear.insert(p.a.id);
    }
    pending.push_back(std::move(p));
  }
  // Two mods on one attire (the launcher moves the newer one to a free attire; this is the same rule for
  // games started without it, and it's the same every start): the attire numbers asked for are given in
  // folder order (A-Z), the first keeping its attire; then the ones that lost theirs and the attire=new
  // ones take the superstar's free attires - none in its own pac and no mod's - in folder order, or are
  // left out with a log line.
  auto place = [&](Pending& p) {
    AttireMod& a = p.a;
    const uint32_t own = g_attire_own[a.id];
    // (replaces the game's or the DLC's: its model is in the pac overlay or a copy of the DLC's pac, PrepareAttirePacks)
    if (own >> a.attire & 1) {
      REXLOG_INFO("[svr2011] attire mods: {} -> superstar {} attire {} (replaces the {}) ({})", a.folder, a.id,
                  a.attire + 1, g_attire_disc[a.id] >> a.attire & 1 ? "game's" : "DLC's", a.name);
      g_attire_mods.push_back(std::move(a));
      return;
    }
    char an[40];
    std::snprintf(an, sizeof an, "ch%03u_x%u.pac", a.id, a.attire + 1);
    const fs::path src = p.folder / p.model;
    if (!Current(overlay / an, {src, p.folder / "manifest.txt"})) {
      svrfmt::Bytes d;
      std::string notes;
      if (svrfmt::ReadFile(src.string(), d) && !FitModelBudget(d, notes)) {
        REXLOG_WARN("[svr2011] attire mods: {}: {} is over the match's 768 KB per-wrestler budget:{} - left out", a.folder,
                    p.model, notes);
        return;
      }
      if (d.empty() || !RenameModel(d, a.id, 0, int(a.attire)) || !svrfmt::WriteFile((overlay / an).string(), d)) {
        REXLOG_WARN("[svr2011] attire mods: {}: {} is not a character model pac (EPK8 with EMD models)", a.folder,
                    p.model);
        return;
      }
      MarkCurrent(overlay / an, {src, p.folder / "manifest.txt"});
    }
    g_extra_mounts.push_back(std::string("smods:\\") + an);
    REXLOG_INFO("[svr2011] attire mods: {} -> superstar {} attire {} (new) ({})", a.folder, a.id, a.attire + 1, a.name);
    g_attire_mods.push_back(std::move(a));
  };
  std::vector<Pending*> later;
  for (auto& p : pending) {
    if (!p.asked) {
      later.push_back(&p);
      continue;
    }
    p.a.attire = uint32_t(p.asked - 1);
    if (g_attire_gear.count(p.a.id) && !(g_attire_own[p.a.id] >> p.a.attire & 1)) {
      REXLOG_WARN("[svr2011] attire mods: {}: superstar {} wears entrance gear - a new attire {} for them doesn't load "
                  "yet (only their own attires can be replaced) - left out", p.a.folder, p.a.id, p.asked);
      continue;
    }
    if (const AttireMod* o = AttireModOf(p.a.id, p.a.attire)) {
      REXLOG_WARN("[svr2011] attire mods: {}: superstar {} attire {} is taken by {} (first folder A-Z keeps it) - it "
                  "takes a free attire", p.a.folder, p.a.id, p.asked, o->folder);
      later.push_back(&p);
      continue;
    }
    place(p);
  }
  std::sort(later.begin(), later.end(), [](const Pending* x, const Pending* y) { return x->folder < y->folder; });
  for (Pending* p : later) {
    uint32_t taken = g_attire_gear.count(p->a.id) ? 0xF : g_attire_own[p->a.id];  // (gear: no new attires)
    for (const auto& o : g_attire_mods)
      if (o.id == p->a.id) taken |= 1u << o.attire;
    p->a.attire = 4;
    for (uint32_t k = 0; k < 4; ++k)
      if (!(taken >> k & 1)) {
        p->a.attire = k;
        break;
      }
    if (p->a.attire >= 4) {
      if (g_attire_gear.count(p->a.id))
        REXLOG_WARN("[svr2011] attire mods: {}: superstar {} wears entrance gear - new attires for them don't load yet "
                    "- left out (switch one off)", p->a.folder, p->a.id);
      else
        REXLOG_WARN("[svr2011] attire mods: {}: superstar {} has no free attire (4 at most) - left out (switch one off)",
                    p->a.folder, p->a.id);
      continue;
    }
    if (p->asked)
      REXLOG_WARN("[svr2011] attire mods: {}: superstar {} attire {} -> attire {} (that one was taken)", p->a.folder,
                  p->a.id, p->asked, p->a.attire + 1);
    place(*p);
  }
}

const Mod* ModOf(uint32_t id) {
  for (const auto& m : g_mods)
    if (m.slot == id) return &m;
  return nullptr;
}

// sub_826A1780(path, 0) for each overlay file; the path in a frame below the caller's.
// Each mount appends the pac's directory (header +4 bytes from 0x800) to the
// file system's directory buffer (vfs+56 start, vfs+60 end; vfs at
// 0x82ED5FEC), which has no room to spare for dozens more: it moves to a
// bigger buffer first. What was registered keeps pointing into the old one,
// which stays as it is.
constexpr uint32_t kVfs = 0x82ED5FEC, kDirStart = 56, kDirEnd = 60;
void GrowDirectory(uint8_t* base) {
  const uint32_t vfs = Rd32(base + kVfs);
  if (!vfs) return;
  const uint32_t start = Rd32(base + vfs + kDirStart), end = Rd32(base + vfs + kDirEnd);
  if (!start || end < start || end - start > (64u << 20)) return;
  uint32_t need = 0x10000;
  for (const auto& m : g_mods) need += uint32_t(2 + m.attire_guests.size()) * 0x4000;  // (a directory each, at most)
  need += uint32_t(g_extra_mounts.size()) * 0x4000;
  const uint32_t at = g_memory->SystemHeapAlloc(end - start + need, 0x40);
  if (!at) return;
  std::memcpy(base + at, base + start, end - start);
  Wr32(base + vfs + kDirStart, at);
  Wr32(base + vfs + kDirEnd, at + (end - start));
  REXLOG_INFO("[svr2011] superstar mods: file system directory {} KB, moved with {} KB more", (end - start) >> 10,
              need >> 10);
}

// ---- Archive list guard (report 44d4c3: big roster, 221 mods - a crash at start, every time, not reproduced here)
// The pac lookup sub_826B87B0(fs, name, out) walks the file system's archives: the first at **(fs+72), the next at
// archive+76, each one's table at archive+64. There, 3 ms after smods:\ch588.pac was mounted, an archive's table
// pointer led to unmapped memory (read of 0x31059004) and the game crashed. Which archive, and why, is not known:
// so before each walk the archives not seen yet are checked (archive record and table readable); one that isn't
// is taken out of the list (the walk skips it - its pac can't be read anyway) and named in the log, once.
// Potential fix only. Test aid: SVR2011_TEST_BAD_ARCHIVE=<n> - after the mods are mounted, archive n of the list
// (0 = the first) gets an unmapped table pointer (0x00001000), to see the guard take it out.
bool Committed(uint32_t at);
constexpr uint32_t kFsArchives = 72, kArchiveTable = 64, kArchiveNext = 76;
std::mutex g_arch_mu;
std::set<uint64_t> g_arch_ok;                           // (archive << 32 | table) pairs checked
std::unordered_map<uint32_t, std::string> g_arch_file;  // archive -> the mounted file it came from (Mount)
uint32_t g_lookup_fs = 0;                               // the file system the lookups are given (r3)

std::string ArchiveName(uint32_t a) {
  const auto it = g_arch_file.find(a);
  return it == g_arch_file.end() ? std::string("a game pac, or one mounted before the mods") : it->second;
}

// The archives of fs in list order (at most 4096; stops at one whose record isn't readable). Records already seen
// readable aren't asked again (Mount lists them twice a file).
std::unordered_set<uint32_t> g_arch_rec_ok;
std::vector<uint32_t> Archives(uint8_t* base, uint32_t fs) {
  std::vector<uint32_t> out;
  if (!fs || !Committed(fs + kFsArchives)) return out;
  const uint32_t head = Rd32(base + fs + kFsArchives);
  if (!head || !Committed(head)) return out;
  std::lock_guard lock(g_arch_mu);
  for (uint32_t a = Rd32(base + head); a && out.size() < 4096; a = Rd32(base + a + kArchiveNext)) {
    if (!g_arch_rec_ok.count(a)) {
      if (!Committed(a) || !Committed(a + kArchiveNext + 3)) break;
      g_arch_rec_ok.insert(a);
    }
    out.push_back(a);
  }
  return out;
}

std::atomic<uint32_t> g_arch_epoch{0};  // (bumped by each mount of ours: the list changed)
void GuardArchives(uint8_t* base, uint32_t fs) {
  // (the whole list is walked when it may have changed - another fs, another first archive, a mount of ours - and
  // every 64th lookup; the lookups come by the thousand while a match loads)
  static std::atomic<uint64_t> seen{0};
  static std::atomic<uint32_t> calls{0}, ok_fs{0}, ok_head{0};  // (fs and its list head, already seen readable)
  if (!fs || (fs != ok_fs.load() && !Committed(fs + kFsArchives))) return;
  ok_fs = fs;
  const uint32_t head0 = Rd32(base + fs + kFsArchives);
  if (!head0 || (head0 != ok_head.load() && !Committed(head0))) return;
  ok_head = head0;
  const uint32_t first = Rd32(base + head0);
  const uint64_t sig = uint64_t(fs ^ first) << 32 | g_arch_epoch.load();
  if (seen.load() == sig && (calls.fetch_add(1) & 63)) return;
  std::lock_guard lock(g_arch_mu);
  seen = sig;
  if (!g_lookup_fs) g_lookup_fs = fs;
  const uint32_t head = Rd32(base + fs + kFsArchives);
  if (!head || !Committed(head)) return;
  uint32_t prev = 0, link = head;  // (link: where the current archive's pointer is stored - *head, or prev + 76)
  size_t pos = 0;
  for (uint32_t a = Rd32(base + head); a && pos < 4096; ++pos) {
    const bool rec_ok = g_arch_rec_ok.count(a) ||
                        (Committed(a) && Committed(a + kArchiveNext + 3) && g_arch_rec_ok.insert(a).second);
    const uint32_t table = rec_ok ? Rd32(base + a + kArchiveTable) : 0;
    const uint64_t key = uint64_t(a) << 32 | table;
    if (rec_ok && (g_arch_ok.count(key) || (table && Committed(table) && Committed(table + 7)))) {
      g_arch_ok.insert(key);
      prev = a, link = a + kArchiveNext, a = Rd32(base + a + kArchiveNext);
      continue;
    }
    const uint32_t next = rec_ok ? Rd32(base + a + kArchiveNext) : 0;
    REXLOG_ERROR("[svr2011] archive guard: archive {} of the list at {:08X} ({}): {} table pointer {:08X}; before "
                 "it {:08X} ({}), after it {:08X} ({}) - taken out of the list (report 44d4c3)",
                 pos, a, ArchiveName(a), rec_ok ? "unreadable" : "record UNREADABLE,", table, prev,
                 prev ? ArchiveName(prev) : "list head", next, next ? ArchiveName(next) : "end");
    Wr32(base + link, next);  // (the walk goes from prev straight to next; an unreadable record ends the list)
    a = next;
  }
}

// Which archives a mount added (the list before and after) - for the guard's line.
void NoteMounted(uint8_t* base, uint32_t fs, const std::vector<uint32_t>& before, const std::string& file) {
  const std::unordered_set<uint32_t> had(before.begin(), before.end());
  const auto now = Archives(base, fs);
  std::lock_guard lock(g_arch_mu);
  for (uint32_t a : now)
    if (!had.count(a)) g_arch_file[a] = file;
  ++g_arch_epoch;
}

void BreakArchiveForTest(uint8_t* base, uint32_t fs) {
  const char* e = std::getenv("SVR2011_TEST_BAD_ARCHIVE");
  if (!e || !*e) return;
  const auto list = Archives(base, fs);
  const size_t n = size_t(std::strtoul(e, nullptr, 10));
  if (n >= list.size()) {
    REXLOG_WARN("[svr2011] archive guard test: no archive {} ({} in the list)", n, list.size());
    return;
  }
  REXLOG_WARN("[svr2011] archive guard test: archive {} at {:08X} ({}) gets table pointer 00001000 (was {:08X})", n,
              list[n], ArchiveName(list[n]), Rd32(base + list[n] + kArchiveTable));
  Wr32(base + list[n] + kArchiveTable, 0x00001000);
  ++g_arch_epoch;
}

void Mount(PPCContext& ctx, uint8_t* base) {
  if (g_mounted || (g_mods.empty() && g_extra_mounts.empty())) return;
  g_mounted = true;
  GrowDirectory(base);
  const auto saved = ctx;
  const uint32_t str = saved.r1.u32 - 0x300;
  const uint32_t fs = g_lookup_fs ? g_lookup_fs : Rd32(base + kVfs);
  REXLOG_INFO("[svr2011] archive guard: {} archives before the mods (file system {:08X}, {})", Archives(base, fs).size(),
              fs, g_lookup_fs ? "the lookups'" : "82ED5FEC's");
  for (const auto& f : g_extra_mounts) {
    std::memcpy(base + str, f.c_str(), f.size() + 1);
    const auto before = Archives(base, fs);
    ctx = saved;
    ctx.r1.u64 = saved.r1.u32 - 0x400;
    ctx.r3.u64 = str;
    ctx.r4.u64 = 0;
    sub_826A1780(ctx, base);
    NoteMounted(base, fs, before, f);
    REXLOG_INFO("[svr2011] superstar mods: mounted {} ({})", f, ctx.r3.u32);
  }
  for (const auto& m : g_mods) {
    std::vector<const std::string*> files = {&m.ch_guest, &m.ssf_guest};
    for (const auto& a : m.attire_guests) files.push_back(&a);
    for (const std::string* p : files) {
      if (p->empty()) continue;
      std::memcpy(base + str, p->c_str(), p->size() + 1);
      const auto before = Archives(base, fs);
      ctx = saved;
      ctx.r1.u64 = saved.r1.u32 - 0x400;
      ctx.r3.u64 = str;
      ctx.r4.u64 = 0;
      sub_826A1780(ctx, base);
      NoteMounted(base, fs, before, *p);
      REXLOG_INFO("[svr2011] superstar mods: mounted {} ({})", *p, ctx.r3.u32);
    }
  }
  REXLOG_INFO("[svr2011] archive guard: {} archives after the mods, {} named", Archives(base, fs).size(),
              g_arch_file.size());
  BreakArchiveForTest(base, fs);
  ctx = saved;
}

void PutName(uint8_t* rec, uint32_t off, const std::string& s) {
  std::memset(rec + off, 0, kNameLen);
  std::memcpy(rec + off, s.data(), std::min<size_t>(s.size(), kNameLen - 1));
}

// The mods' records and profiles. A slot is set up from the base only when it
// isn't this mod's yet - a save's copy (with the player's edits) stays:
// - the record when its name isn't the mod's (a new mod, or a save from
//   before it): the base's, with the mod's names, own id, selectable and DLC;
// - the profile (moves, entrance, ...) while it is still the blank one
//   CHAR/PRO loaded for the slot (g_blank).
// Pool ids no mod has (a mod removed since the save) are not selectable.
// The game reloads CHAR/DAT and CHAR/PRO after a save has loaded (the DLC
// scan, sub_825A09B0), which puts the slots' placeholders back: what a slot
// held just before (the save's copy, the player's edits) is kept (Remember)
// and goes back instead of the base's.
std::vector<std::pair<uint32_t, svrfmt::Bytes>> g_blank;  // slot -> CHAR/PRO's profile
// (g_blank and g_kept grow in the loaders' hooks while CheckModProfiles reads
// them on the game thread)
std::mutex g_slots_mutex;
struct Kept {
  uint32_t slot = 0;
  svrfmt::Bytes record, profile;
  bool take_moves = false, take_entrance = false;  // (per-mod saves: a part of `profile` the mod's update replaces)
};
std::vector<Kept> g_kept;
void RecordStubs(uint8_t* base);     // (per-mod saves, below)
void PutBackEntries(uint8_t* base);

Kept& KeptFor(uint32_t slot) {
  for (auto& k : g_kept)
    if (k.slot == slot) return k;
  g_kept.push_back({slot, {}, {}});
  return g_kept.back();
}

// A slot's placeholder profile can come in several versions: DLC Vol03
// ships its own chEtc.pac whose CHAR/PRO placeholders for ids 59-69 differ
// from the disc's, and the game reloads CHAR/PRO from it at each DLC scan.
// Every version the loader writes into a mod's slot is kept (RecordBlanks).
bool IsBlank(uint32_t slot, const uint8_t* profile) {
  bool any = false;
  for (const auto& b : g_blank)
    if (b.first == slot) {
      any = true;
      if (!std::memcmp(profile, b.second.data(), kProfileSize)) return true;
    }
  return !any;  // (CHAR/PRO not loaded yet: nothing of the mod's there)
}

// Before CHAR/DAT or CHAR/PRO (re)loads: the mods' slots as they are.
void Remember(uint8_t* base) {
  std::lock_guard lock(g_slots_mutex);
  for (const auto& m : g_mods) {
    const uint32_t si = svr2011::RosterIndex(base, m.slot);
    if (si >= 512) continue;
    const uint8_t* sr = base + svr2011::RosterEntry(kRecords, kRecordSize, si);
    if (std::strncmp(reinterpret_cast<const char*>(sr + kFullName), m.name.c_str(), kNameLen - 1)) continue;
    Kept& k = KeptFor(m.slot);
    k.record.assign(sr, sr + kRecordSize);
    const uint8_t* sp = base + svr2011::RosterEntry(kProfiles, kProfileSize, si);
    if (!IsBlank(m.slot, sp)) k.profile.assign(sp, sp + kProfileSize);
  }
}

// The record's crowd signs: the mod's own (crowd_signs.cpp adds them at
// ModSignBase + 1..4, repeated to fill 4), else its base's.
void SetSigns(uint8_t* sr, const uint8_t* br, const Mod& m) {
  for (uint32_t k = 0; k < 4; ++k) {
    if (m.signs) {
      const uint32_t v = svr2011::ModSignBase(m.key) + 1 + k % m.signs;
      sr[kSignIds + k * 2] = uint8_t(v >> 8), sr[kSignIds + k * 2 + 1] = uint8_t(v);
    } else {
      sr[kSignIds + k * 2] = br[kSignIds + k * 2], sr[kSignIds + k * 2 + 1] = br[kSignIds + k * 2 + 1];
    }
  }
}

// A mod's record never has its base's select-grid tile (+226): the grid's
// tile -> record lookup takes the last record with the tile's number, the
// mod's copy (DLC, in the EXTRA list instead), and the base's tile picked
// nobody - Stone Cold, Matt Hardy, Mr. McMahon and William Regal couldn't be
// chosen (2.0.3 / 2.0.4). 0 = no tile, as the placeholders have.
// Its height (manifest height=): record +28 is the superstar's scale, 4.12
// fixed point (4096 = 1.0) - the character's skeleton is built with its bone
// lengths times it, and grapples / IK follow. Always from the base's value
// (never compounding over a kept or saved record); clamped to what the
// game's moves still fit.
// Universe's brand (record +16 + mode; Universe +17: 0 RAW, 1 SmackDown, 4 the legends, 6 the unused ids). A mod
// built on an unused id (base 115 ...) carried that 6, and the rankings of every brand's title skip anyone not on the
// title's brand (sub_825AF0F0 -> sub_828B8038(id, 1)): only the Unified Tag ranking, which takes teams, showed mods
// (2.2.0 report e7e305). A 6 becomes RAW or SmackDown, by the slot (both brands get mods); a brand the player set stays.
// But FREE AGENT in Universe is that same 6 (2.2.1 report fe6cee: AJ Styles set to free agent went back to a brand
// at the next match / Universe start - every record write made it RAW or SmackDown again). So only a record whose
// other brand byte (+16) is 6 too - the base's "no brand", carried - is given one, once: +16 takes the same brand,
// which marks the record done. A 6 at +17 with a brand at +16 is the player's free agent and stays.
constexpr uint32_t kBrand = 16, kUniverseBrand = 17;
void UniverseBrand(uint8_t* sr, const Mod& m) {
  if (sr[kBrand] != 6) return;  // (done, or a branded base: +17 is the player's - a 6 there is FREE AGENT)
  if (sr[kUniverseBrand] == 6) {
    sr[kUniverseBrand] = uint8_t(m.slot & 1);
    static std::set<uint32_t> told;
    if (told.insert(m.slot).second)
      REXLOG_INFO("[svr2011] superstar mods: id {} in Universe on {} (its base's record had no brand)", m.slot,
                  m.slot & 1 ? "SmackDown" : "RAW");
  }
  sr[kBrand] = sr[kUniverseBrand];  // (a 2.2.1 save's mod already moved off 6: marked too, as it is)
}

void SetHeight(uint8_t* sr, const uint8_t* br, const Mod& m) {
  if (m.height <= 0) return;
  const long v = std::clamp(std::lround(Rd16(br + kScale) * m.height), 3300L, 4900L);
  if (Rd16(sr + kScale) != uint32_t(v))
    REXLOG_INFO("[svr2011] superstar mods: id {} height x{:.2f} ({} -> {})", m.slot, m.height, Rd16(br + kScale), v);
  sr[kScale] = uint8_t(v >> 8), sr[kScale + 1] = uint8_t(v);
}

void OwnSelectTile(uint8_t* sr, const uint8_t* br) {
  if (Rd16(sr + kSelectTile) && Rd16(sr + kSelectTile) == Rd16(br + kSelectTile)) sr[kSelectTile] = sr[kSelectTile + 1] = 0;
}

// A slot that changed hands at a save load (ApplyRecords: another mod's record there) gets this mod's profile -
// but the save's own profile for the slot (the old mod's moves, entrance and user movie) is written after that:
// sub_82594C78, whose hook does the handover, loads the records; the profiles come a moment later, after the hooks.
// With the record this mod's by then, every later pass kept the old mod's profile as a player's edit (a mod swapped
// into a slot played the old one's entrance and movie; 25 Oct). So the profile given is watched for a short while
// (RedoHandovers, once a frame and before a match's people are made): the first change in that time is the save's
// write, and the handover is made again; a change after it (a player's CREATE AN ENTRANCE edit) stays.
struct Handover {
  svrfmt::Bytes given;  // the profile the slot was given
  int frames = 0;       // frames left to watch it
};
std::map<uint32_t, Handover> g_handed;
// ApplyRecords' shared state - g_handed, g_temp_saved, g_stale, its "told" list - and RedoHandovers' / the fetched
// mods' (TempFromSave, OnlineTempForSave): the save loader's thread and the game thread (CheckModProfiles, once a pad
// read) both ran ApplyRecords at a save load, and its told list's growth wrote through a freed buffer (crash
// 24 Nov, a mod in the save's set-up). Recursive: ApplyRecords calls RedoHandovers. Lock order: g_slots_mutex (held
// by CheckModProfiles when it calls in) before this one; nothing holding this one takes g_slots_mutex.
std::recursive_mutex g_apply_mutex;
constexpr int kHandoverFrames = 600;  // (10 s; the save's write comes within milliseconds)
void RedoHandovers(uint8_t* base, bool frame);

// A fetched mod's id (temp, this run only): its record + profile as the save had them before the mod was put
// there - written back into the save it builds (OnlineTempForSave), so the save never keeps the host's mod and
// a player's mod given that id later never meets its data. Taken at the first apply after a save load.
std::map<uint32_t, std::vector<uint8_t>> g_temp_saved, g_temp_live;  // id -> record + profile

// The fetched mods' ids as the save FILE has them (<saves>\SaveData.dat, the last one loaded or written - never one
// with a fetched mod in it: 0x18-byte header; records at file 0x1C + index * 260, profiles at 0x18 + 0x3C160 +
// index * 1056 - checked against the live tables). Not the live tables nor the in-memory image (*0x82E407B4): the
// game rebuilds that from the tables, and the start's own apply put the mod in them before (s4save: the base's
// profile in the save, B vs A). Read before each save is built and at a save load; no file (a new player): the
// first ApplyRecords' snapshot stays. Proof: a save built with a fetched mod loaded = byte-identical to one without.
fs::path g_save_file;

void TempFromSave(uint8_t* base) {
  std::lock_guard<std::recursive_mutex> apply_lock(g_apply_mutex);  // (shared with the other thread: g_apply_mutex)
  constexpr size_t kHeader = 0x18, kSaveProfiles = 0x3C160;
  if (g_save_file.empty() || std::none_of(g_mods.begin(), g_mods.end(), [](const Mod& m) { return m.temp; })) return;
  svrfmt::Bytes file;
  if (!svrfmt::ReadFile(g_save_file.string(), file) || file.size() < kHeader + kSaveProfiles + 512 * kProfileSize) return;
  for (const auto& m : g_mods) {
    if (!m.temp) continue;
    const uint32_t si = svr2011::RosterIndex(base, m.slot);
    if (si >= 512) continue;
    const uint8_t* r = file.data() + kHeader + 4 + si * kRecordSize;  // (records: 4 bytes after the header)
    const uint8_t* p = file.data() + kHeader + kSaveProfiles + si * kProfileSize;
    std::vector<uint8_t> b(r, r + kRecordSize);
    b.insert(b.end(), p, p + kProfileSize);
    g_temp_saved[m.slot] = std::move(b);
  }
}

// ---- The save cleaner's reference (the launcher's Saves tab, "Clean save of unused mods"; save_cleaner.c): each
// mod id's placeholder record and profile as CHAR/DAT and CHAR/PRO load them - before this run loads a save, ids
// no mod holds now - in <saves>/.universe/pool_placeholders.bin. A save whose record or profile at a mod id is none
// of them holds a mod's data (one removed or turned off: its name, moves, entrance, Threads, edits); the launcher
// writes the placeholder back. (DLC ids 59-69 have a version per DLC chEtc: each one seen is kept.)
// With them each id's 40-byte entry (block B +0x3E648 + index * 40: kEntries40, the per-mod saves' 'E40 ').
// The file: "SVRPOOL2", u32 record size, u32 profile size, u32 entry size, u32 the records', the profiles' and the
// entries' offsets in SaveData.dat, u32 count, then per version: u16 id, u16 index (little-endian), the record (its
// selectable byte 0), the profile, the entry.
bool g_save_loaded = false;  // (a save was loaded this run: the slots hold its data now, not the placeholders)
std::map<uint32_t, std::vector<svrfmt::Bytes>> g_pool_blank;  // id -> versions (record + profile)

void KeepPoolPlaceholders(uint8_t* base) {
  constexpr uint32_t kEntry = 0x82E7C918 + 0x3E648, kEntrySize = 40;  // (kEntries40, below)
  constexpr uint32_t kFileProfiles = 0x18 + 0x3C160;                  // (CheckSavedProfiles: kProfiles in the file)
  if (g_save_loaded || g_save_file.empty()) return;
  bool added = false;
  for (uint32_t id : kPool) {
    if (ModOf(id)) continue;
    const uint32_t si = svr2011::RosterIndex(base, id);
    if (si >= 512) continue;
    const uint8_t* r = base + svr2011::RosterEntry(kRecords, kRecordSize, si);
    if (base[0x82DB3AE0 + id] == 1 && !r[kFullName]) continue;  // (CHAR/DAT not loaded yet; an absent id: as it is)
    svrfmt::Bytes b(r, r + kRecordSize);
    b[kSelectable] = 0;
    b.insert(b.end(), base + svr2011::RosterEntry(kProfiles, kProfileSize, si), base + svr2011::RosterEntry(kProfiles, kProfileSize, si) + kProfileSize);
    b.insert(b.end(), base + svr2011::RosterEntry(kEntry, kEntrySize, si), base + svr2011::RosterEntry(kEntry, kEntrySize, si) + kEntrySize);
    b.insert(b.begin(), {uint8_t(id), uint8_t(id >> 8), uint8_t(si), uint8_t(si >> 8)});
    auto& v = g_pool_blank[id];
    if (std::find(v.begin(), v.end(), b) != v.end()) continue;
    v.push_back(std::move(b));
    added = true;
  }
  if (!added) return;
  auto u32 = [](std::string& s, uint32_t v) { s.append(reinterpret_cast<const char*>(&v), 4); };
  std::string out = "SVRPOOL2";
  u32(out, kRecordSize), u32(out, kProfileSize), u32(out, kEntrySize);
  u32(out, 0x1C), u32(out, kFileProfiles), u32(out, kEntry - kProfiles + kFileProfiles);
  uint32_t n = 0;
  for (const auto& [id, v] : g_pool_blank) n += uint32_t(v.size());
  u32(out, n);
  for (const auto& [id, v] : g_pool_blank)
    for (const auto& b : v) out.append(reinterpret_cast<const char*>(b.data()), b.size());
  std::error_code ec;
  const fs::path f = g_save_file.parent_path() / ".universe" / "pool_placeholders.bin";
  fs::create_directories(f.parent_path(), ec);
  const fs::path tmp = f.string() + ".tmp";
  {
    std::ofstream o(tmp, std::ios::binary | std::ios::trunc);
    o.write(out.data(), std::streamsize(out.size()));
    if (!o) return;
  }
  fs::rename(tmp, f, ec);
  if (!ec) REXLOG_INFO("[svr2011] superstar mods: {} mod ids' placeholders ({} versions) for the save cleaner: {}",
                       g_pool_blank.size(), n, f.string());
}

// Which mod each slot's profile in the save was made for (13, 2.1.6 hold): <saves>/.universe/mod_profiles.txt,
// "<id><TAB><folder><TAB><fingerprint>" a line, written when the game writes its save. A slot whose mod is another
// one now (its id given to a new mod - slots.txt) or the same one changed (an update: other moves, entrance, movie)
// has a stale profile in the save - kept, it played the old moves and entrance under the new mod (a same name kept
// it as "the player's edits"). At a save load such a slot is handed over (ApplyRecords: the mod's own profile;
// RedoHandovers: again after the save's late write). A save from before the file: a slot whose saved profile has
// fewer than half of the mod's own moves (or, with none, not its entrance) is taken as another mod's.
// Slots whose record and profile are this run's mod's own (report 354d4e): the save's marks (mod_profiles.txt) name
// this mod with this version, or this run already set the slot up after the save's load. The game lets a player
// rename a superstar (the record's full name, +34; its second name +102 stays): Misawa renamed "Mitsuharu Misawa"
// read as "another mod held this slot" at the next record pass, and his edited move-set was replaced by his base's
// (John Cena's). For these slots the name is no test of who owns them.
std::set<uint32_t> g_owned;
std::mutex g_owned_mutex;
bool Owned(uint32_t slot) {
  std::lock_guard lock(g_owned_mutex);
  return g_owned.count(slot) > 0;
}
void SetOwned(uint32_t slot) {
  std::lock_guard lock(g_owned_mutex);
  g_owned.insert(slot);
}
// The mod's display name when the save was written (the marks' 4th field, from 2.2.6): an update that renames the
// mod keeps its slot's record - with the player's edits - as the mod's (ApplyRecords' second-name test).
std::map<uint32_t, std::string> g_marked_name;
std::string MarkedName(uint32_t slot) {
  std::lock_guard lock(g_owned_mutex);
  const auto it = g_marked_name.find(slot);
  return it == g_marked_name.end() ? std::string() : it->second;
}
// Two record names the same (the game's 31 characters), letter case aside.
bool SameName(const char* a, const std::string& b) {
  for (uint32_t i = 0; i < kNameLen - 1; ++i) {
    const unsigned char x = static_cast<unsigned char>(a[i]), y = i < b.size() ? static_cast<unsigned char>(b[i]) : 0;
    if (std::tolower(x) != std::tolower(y)) return false;
    if (!x) return true;
  }
  return true;
}

std::set<uint32_t> g_stale;  // slots to hand over at this load's ApplyRecords
// slots whose saved profile the player edited in one part only: (take the mod's moves, take its entrance) at this
// load's ApplyRecords (TakeOwnParts) - the rest of the profile, the player's, kept
std::map<uint32_t, std::pair<bool, bool>> g_take_parts;
fs::file_time_type g_marks_seen;
fs::path MarksFile() { return g_save_file.empty() ? fs::path() : g_save_file.parent_path() / ".universe" / "mod_profiles.txt"; }
fs::file_time_type SaveWriteTime() {
  std::error_code ec;
  const auto t = fs::last_write_time(g_save_file, ec);
  return ec ? fs::file_time_type{} : t;
}

// A line: id, folder, fingerprint, the mod's name, and (from 2.2.8) "own=" the OwnHash of the profile the mod itself
// gives the slot now - at the next load a saved profile that still hashes so was never edited (CheckSavedProfiles).
void WriteMarks(const uint8_t* base) {
  const fs::path f = MarksFile();
  if (f.empty()) return;
  std::error_code ec;
  fs::create_directories(f.parent_path(), ec);
  if (FILE* t = std::fopen(f.string().c_str(), "wb")) {
    std::vector<uint8_t> own(kProfileSize);
    for (const auto& m : g_mods)
      if (!m.temp) {
        std::string name = m.name;  // (the mod's display name now: an update that renames it is still it)
        for (char& c : name)
          if (c == '\t' || c == '\n' || c == '\r') c = ' ';
        std::fprintf(t, "%u\t%s\t%08X\t%s", m.slot, m.folder.c_str(), m.fingerprint, name.c_str());
        if (OwnProfile(base, m, own.data())) {
          // (own= kept for older games; ownm= / owne= the two parts, from 2.2.8: CheckSavedProfiles decides each)
          std::fprintf(t, "\town=%08X\townm=%08X\towne=%08X", OwnHash(own.data()), OwnHashMoves(own.data()),
                       OwnHashEntrance(own.data()));
          if (const uint32_t si = svr2011::RosterIndex(base, m.slot); si < 512 && std::getenv("SVR2011_TEST_SLOT_LOG"))
            REXLOG_INFO("[svr2011] superstar mods: test - id {} ({}) own {:08X}, the slot's profile now {:08X}", m.slot,
                        m.folder, OwnHash(own.data()),
                        OwnHash(base + svr2011::RosterEntry(kProfiles, kProfileSize, si)));
        }
        std::fprintf(t, "\n");
      }
    std::fclose(t);
  }
  REXLOG_INFO("[svr2011] superstar mods: the save written - which mod each slot's profile is: {}", f.string());
}

void CheckSavedProfiles(uint8_t* base) {
  constexpr size_t kHeader = 0x18, kSaveProfiles = 0x3C160;
  g_stale.clear();
  g_take_parts.clear();
  {
    std::lock_guard lock(g_owned_mutex);
    g_owned.clear();  // (a save loaded: who owns each slot is this save's, below and in ApplyRecords)
    g_marked_name.clear();
  }
  g_marks_seen = SaveWriteTime();  // (the save just loaded: not a write)
  svrfmt::Bytes file;
  const bool read = !g_save_file.empty() && svrfmt::ReadFile(g_save_file.string(), file);
  if (std::getenv("SVR2011_TEST_SLOT_LOG"))
    REXLOG_INFO("[svr2011] superstar mods: test - saved profiles checked: {} ({} bytes)", g_save_file.string(),
                read ? file.size() : 0);
  if (!read || file.size() < kHeader + kSaveProfiles + 512 * kProfileSize) return;
  struct Mark {
    std::string folder;
    uint32_t fp = 0;
    std::string name;  // (the mod's display name at the write; "" in a mark from before 2.2.6)
    bool has_own = false;  // (the own= hash: from 2.2.8)
    uint32_t own = 0;
    bool has_parts = false;  // (ownm= / owne=: the two parts, from 2.2.8's split)
    uint32_t own_moves = 0, own_entrance = 0;
  };
  std::map<uint32_t, Mark> marks;
  if (FILE* t = std::fopen(MarksFile().string().c_str(), "rb")) {
    char line[700];
    while (std::fgets(line, sizeof line, t)) {
      char folder[512] = {}, name[128] = {};
      unsigned id = 0, fp = 0, own = 0;
      int at = 0;
      if (std::sscanf(line, "%u\t%511[^\t]\t%x%n", &id, folder, &fp, &at) == 3) {
        Mark mk{folder, fp, ""};
        if (line[at] == '\t' && std::sscanf(line + at + 1, "%127[^\t\r\n]", name) == 1) mk.name = name;
        // (own= found by its tab and key, not after the name: an empty name (manifest "name=") or one past 127
        // characters left the field unread - the slot then kept its profile and the mod's updates never reached it)
        if (const char* o = std::strstr(line + at, "\town="); o && std::sscanf(o + 5, "%x", &own) == 1)
          mk.has_own = true, mk.own = own;
        unsigned om = 0, oe = 0;
        if (const char* a = std::strstr(line + at, "\townm="), *b = std::strstr(line + at, "\towne=");
            a && b && std::sscanf(a + 6, "%x", &om) == 1 && std::sscanf(b + 6, "%x", &oe) == 1)
          mk.has_parts = true, mk.own_moves = om, mk.own_entrance = oe;
        marks[id] = mk;
      }
    }
    std::fclose(t);
  }
  for (const auto& m : g_mods) {
    if (m.temp) continue;
    const uint32_t si = svr2011::RosterIndex(base, m.slot);
    if (si >= 512) continue;
    const uint8_t* p = file.data() + kHeader + kSaveProfiles + si * kProfileSize;
    if (std::getenv("SVR2011_TEST_SLOT_LOG"))
      REXLOG_INFO("[svr2011] superstar mods: test - id {} is save index {} (id 100's: {}), fingerprint {:08X}, saved "
                  "profile own hash {:08X}", m.slot, si, svr2011::RosterIndex(base, 100), m.fingerprint, OwnHash(p));
    if (IsBlank(m.slot, p)) continue;  // (the placeholder saved: the mod's own profile goes in anyway)
    std::string why;
    if (const auto k = marks.find(m.slot); k != marks.end()) {
      // The same mod in the slot is never handed over for its version alone - a fingerprint differs after every
      // update of the port's formula as well as the mod's (2.2.5's movie number, 2.2.7's per-attire keys: each wiped
      // every player's edits). A saved profile that still hashes as the mod's own profile did at the save (own=) was
      // never edited: the updated mod's own goes in, so its author's changes arrive. One that differs holds the
      // player's edits: kept (the theme and movie still brought up to date, SetEntranceMedia). No own= (a mark from
      // before 2.2.8): kept.
      // (test aid SVR2011_TEST_SLOT_OLD_RULE=1: 2.2.7's rule - any other fingerprint hands over)
      static const bool old_rule = std::getenv("SVR2011_TEST_SLOT_OLD_RULE") != nullptr;
      bool keep_edits = false;
      if (k->second.folder == m.folder && !SameVersion(m, k->second.fp) && !old_rule) {
        // (2.2.8: with ownm= / owne= each part on its own - a part the player didn't edit takes the update, the
        // other keeps the player's edits; a mark with own= only: the whole profile as one, as 2.2.7.1's own rule)
        const bool moves_unedited = k->second.has_parts && OwnHashMoves(p) == k->second.own_moves;
        const bool entrance_unedited = k->second.has_parts && OwnHashEntrance(p) == k->second.own_entrance;
        if (k->second.has_parts && moves_unedited != entrance_unedited) {
          keep_edits = true;
          g_take_parts[m.slot] = {moves_unedited, entrance_unedited};
          REXLOG_INFO("[svr2011] superstar mods: id {} ({}) - an update of the mod: the {} the player didn't edit "
                      "take the update, the player's {} kept", m.slot, m.folder,
                      moves_unedited ? "moves" : "entrance", moves_unedited ? "entrance" : "moves");
        } else if (k->second.has_parts ? moves_unedited && entrance_unedited
                                       : k->second.has_own && OwnHash(p) == k->second.own) {
          why = "an update of " + m.folder + ", the slot never edited";
        } else {
          keep_edits = true;
          REXLOG_INFO("[svr2011] superstar mods: id {} ({}) - the mod is another version than at the save; the save's "
                      "profile {}: kept", m.slot, m.folder,
                      k->second.has_own ? "holds the player's edits" : "is kept (a save from before 2.2.8)");
        }
      }
      if (!why.empty() || keep_edits) {
        if (keep_edits) {
          SetOwned(m.slot);
          std::lock_guard lock(g_owned_mutex);
          if (!k->second.name.empty()) g_marked_name[m.slot] = k->second.name;
        }
      } else if (k->second.folder != m.folder) why = "made for " + k->second.folder;
      else if (!SameVersion(m, k->second.fp)) why = "made for an older " + m.folder;
      else {
        SetOwned(m.slot);  // (this mod's, this version: a renamed record stays its)
        std::lock_guard lock(g_owned_mutex);
        if (!k->second.name.empty()) g_marked_name[m.slot] = k->second.name;
      }
    } else {
      // (a save from before the file, or a slot new to it: does the profile look like this mod's?)
      size_t own = 0, same = 0;
      for (const auto& [off, id] : m.moves)
        if (off + 1u < kEntrance && svr2011::MoveUsable(id)) ++own, same += (p[off] << 8 | p[off + 1]) == id;
      const int ent = p[kEntrance + 0x14] << 8 | p[kEntrance + 0x15];
      if (own ? same * 2 < own : m.entrance >= 0 && ent != m.entrance)
        why = own ? fmt::format("{} of its {} own moves", same, own) : fmt::format("entrance {} not {}", ent, m.entrance);
    }
    if (why.empty()) continue;
    g_stale.insert(m.slot);
    REXLOG_INFO("[svr2011] superstar mods: id {} ({}) - the save's profile isn't this mod's ({}): its own moves and "
                "entrance instead", m.slot, m.folder, why);
  }
}

// Once a frame: the game wrote its save - the marks follow (the slots hold these mods' profiles now).
void MarksTick(uint8_t* base) {
  static uint32_t frames = 0;
  if (g_save_file.empty() || ++frames % 60) return;
  // Test aid: SVR2011_TEST_SLOT_LOG=1 - each mod slot's entrance number and first own move, when they change
  // (the profile a slot ends up with after a load and the save's late write)
  if (static const bool on = std::getenv("SVR2011_TEST_SLOT_LOG") != nullptr; on) {
    static std::map<uint32_t, uint32_t> last;
    for (const auto& m : g_mods) {
      const uint32_t si = svr2011::RosterIndex(base, m.slot);
      if (si >= 512) continue;
      const uint8_t* sp = base + svr2011::RosterEntry(kProfiles, kProfileSize, si);
      const uint32_t ent = sp[kEntrance + 0x14] << 8 | sp[kEntrance + 0x15];
      const uint32_t mv = m.moves.empty() ? 0 : uint32_t(sp[m.moves[0].first] << 8 | sp[m.moves[0].first + 1]);
      if (last.count(m.slot) && last[m.slot] == (ent << 16 | mv)) continue;
      last[m.slot] = ent << 16 | mv;
      REXLOG_INFO("[svr2011] superstar mods: test - id {} ({}) entrance {} first own move {} (the mod's: {} / {})",
                  m.slot, m.folder, ent, mv, m.entrance, m.moves.empty() ? 0 : m.moves[0].second);
    }
  }
  // (test aid SVR2011_TEST_WRITE_MARKS=<s>: the marks written once that many seconds after the start, as a save would)
  if (static const int at = std::getenv("SVR2011_TEST_WRITE_MARKS") ? std::atoi(std::getenv("SVR2011_TEST_WRITE_MARKS")) : 0;
      at > 0) {
    static const auto t0 = std::chrono::steady_clock::now();
    static bool done = false;
    if (!done && std::chrono::steady_clock::now() - t0 >= std::chrono::seconds(at)) done = true, WriteMarks(base);
  }
  const auto t = SaveWriteTime();
  if (t == fs::file_time_type{} || t == g_marks_seen) return;
  const bool first = g_marks_seen == fs::file_time_type{};
  g_marks_seen = t;
  if (first) return;  // (the save there at the start: not one written now)
  WriteMarks(base);
}

// A mod's record selectable: a fetched one (temp) only while the game is online (its lobby and matches) - the
// offline game (WWE Universe's own generation at a save load, the other modes) never sees it in the roster, so
// nothing it makes for the save differs from a start without it.
uint8_t Selectable(const Mod& m) { return m.temp && !svr2011::P2POnlineMode() ? 0 : 1; }

// A slot's placeholder record name (CHAR/DAT's): "0" on a pool id, "DLC <n>" on a free DLC id (59-69).
bool PlaceholderName(uint32_t slot, const std::string& name) {
  if (name.empty() || name == "0") return true;
  if (slot < 59 || slot > 69 || name.size() < 5 || name.compare(0, 4, "DLC ") != 0) return false;
  return std::all_of(name.begin() + 4, name.end(), [](char c) { return c >= '0' && c <= '9'; });
}

void ApplyRecords(uint8_t* base) {
  std::lock_guard<std::recursive_mutex> apply_lock(g_apply_mutex);  // (shared with the other thread: g_apply_mutex)
  // Test aid: SVR2011_TEST_ID_TABLE=1 - once, the ids whose present flag
  // (0x82DB3AE0 + id, sub_828B7078) is off, with their record index and name.
  if (static bool told = false; !told && std::getenv("SVR2011_TEST_ID_TABLE")) {
    told = true;
    std::string absent;
    int n = 0;
    for (uint32_t id = 0; id < 322; ++id) {
      if (base[0x82DB3AE0 + id] == 1) continue;
      const uint32_t si = svr2011::RosterIndex(base, id);
      absent += fmt::format(" {}:{}:{}", id, si, si < 512 ? base[svr2011::RosterEntry(kRecords, kRecordSize, si) + kFullName] : 0);
      ++n;
    }
    REXLOG_INFO("[svr2011] superstar mods: test - {} ids absent (id:index:name byte){}", n, absent);
  }
  for (uint32_t id : kPool) {
    if (ModOf(id)) continue;
    const uint32_t si = svr2011::RosterIndex(base, id);
    if (si < 512) base[svr2011::RosterEntry(kRecords, kRecordSize, si) + kSelectable] = 0;
  }
  for (const auto& m : g_mods) {
    const uint32_t bi = svr2011::RosterIndex(base, m.base), si = svr2011::RosterIndex(base, m.slot);
    if (bi >= 512 || si >= 512 || bi == si) continue;
    uint8_t* br = base + svr2011::RosterEntry(kRecords, kRecordSize, bi);
    uint8_t* sr = base + svr2011::RosterEntry(kRecords, kRecordSize, si);
    if (!br[kFullName]) continue;  // (not loaded yet)
    if (m.temp && !g_temp_saved.count(m.slot)) {  // (the id as it was, an unused pool slot: not selectable)
      std::vector<uint8_t> b(sr, sr + kRecordSize);
      b[kSelectable] = 0;
      const uint8_t* sp = base + svr2011::RosterEntry(kProfiles, kProfileSize, si);
      b.insert(b.end(), sp, sp + kProfileSize);
      g_temp_saved[m.slot] = std::move(b);
    }
    uint8_t* bp = base + svr2011::RosterEntry(kProfiles, kProfileSize, bi);
    uint8_t* sp = base + svr2011::RosterEntry(kProfiles, kProfileSize, si);
    bool have_blank = false;
    for (const auto& b : g_blank) have_blank |= b.first == m.slot;
    if (have_blank && IsBlank(m.slot, sp)) {
      const Kept* k = nullptr;
      for (const auto& x : g_kept)
        if (x.slot == m.slot && !x.profile.empty()) k = &x;
      if (k) {
        std::memcpy(sp, k->profile.data(), kProfileSize);
        svr2011::ThreadsSlots(sp, m.folder);  // (Threads slots: kept by folder)
        if (k->take_moves || k->take_entrance) {  // (the .dat's one unedited part: the mod's update - ReadModSave)
          TakeOwnParts(base, m, sp, bp, k->take_moves, k->take_entrance);
          if (FirstTime(fmt::format("take parts {}", m.slot)))
            REXLOG_INFO("[svr2011] per-mod saves: id {} ({}) - the update's {} put in, the player's {} kept", m.slot,
                        m.folder, k->take_moves ? "moves" : "entrance", k->take_moves ? "entrance" : "moves");
        }
      } else {
        std::memcpy(sp, bp, kProfileSize);
        svr2011::ThreadsSlots(sp, m.folder);  // (not the base's Threads slots)
        SetOwnMoves(sp, m);
        if (FirstTime(fmt::format("profile {} {}", m.base, m.slot)))
          REXLOG_INFO("[svr2011] superstar mods: profile {} -> id {}{}", m.base, m.slot,
                      m.moves.empty() && m.entrance < 0 ? "" : " (its own moves / entrance)");
      }
    }
    if (have_blank) SetEntranceMedia(sp, m, bp);
    if (have_blank && IsBlank(m.slot, sp)) {  // (still "blank" as set up: CheckModProfiles mustn't redo it)
      std::lock_guard lock(g_set_up_mutex);
      if (!g_set_up.count(m.slot))
        REXLOG_INFO("[svr2011] superstar mods: id {} as set up equals one of its placeholder versions - not set up "
                    "again while it holds this", m.slot);
      g_set_up[m.slot].assign(sp, sp + kProfileSize);
    }
    SetSigns(sr, br, m);
    // (the save's profile for the slot made for another mod or an older version of this one: CheckSavedProfiles)
    const bool stale = g_stale.erase(m.slot) > 0;
    if (stale) {
      std::memcpy(sp, bp, kProfileSize);
      svr2011::ThreadsSlots(sp, m.folder);
      SetOwnMoves(sp, m);
      SetEntranceMedia(sp, m, bp);
      g_handed[m.slot] = {svrfmt::Bytes(sp, sp + kProfileSize), kHandoverFrames};  // (RedoHandovers)
      REXLOG_INFO("[svr2011] superstar mods: profile {} -> id {} (its saved profile was another mod's)", m.base, m.slot);
    }
    // (an update of the mod, the slot edited in one part: the other part from the mod's new version - CheckSavedProfiles)
    if (const auto tp = g_take_parts.find(m.slot); tp != g_take_parts.end() && !stale) {
      TakeOwnParts(base, m, sp, bp, tp->second.first, tp->second.second);
      g_handed[m.slot] = {svrfmt::Bytes(sp, sp + kProfileSize), kHandoverFrames};  // (RedoHandovers)
      REXLOG_INFO("[svr2011] superstar mods: id {} ({}) - the update's {} put in, the player's {} kept", m.slot, m.folder,
                  tp->second.first ? "moves" : "entrance", tp->second.first ? "entrance" : "moves");
      g_take_parts.erase(tp);
    }
    const bool same_name =!std::strncmp(reinterpret_cast<char*>(sr + kFullName), m.name.c_str(), kNameLen - 1);
    // A player's rename changes the full name only (+34); the second name (+102) stays the one the mod's record
    // was given (354d4e: "Mitsuharu Misawa" renamed, +102 kept). A record with another second name is another
    // mod's, left in the save on this id - a removed mod's (report e5c301, 2.2.5: "Cody Rhodes" on 148 in both names,
    // the id given to Edge '99 after a reinstall; the marks named Edge '99 once a save was written, and from then on
    // Edge '99 played as Cody Rhodes with his moves and entrance). The marks say which mod the slot was given, not
    // whose record the save holds there: so it is handed over.
    const std::string held(reinterpret_cast<char*>(sr + kFullName), 0, strnlen(reinterpret_cast<char*>(sr + kFullName), kNameLen));
    // (letter case aside; an update that renamed the mod: its name in the save's marks)
    const std::string was_named = MarkedName(m.slot);
    const char* second = reinterpret_cast<char*>(sr + kSecondName);
    const bool renamed_mod = !was_named.empty() && !SameName(second, m.name) && SameName(second, was_named);
    const bool own_second = SameName(second, m.name) || renamed_mod;
    const bool marked = !same_name && !stale && Owned(m.slot) && !PlaceholderName(m.slot, held);
    if (marked && !own_second && FirstTime(fmt::format("other record {} {:.32}", m.slot, held)))
      REXLOG_INFO("[svr2011] superstar mods: id {} ({}) holds \"{:.32}\" (second name \"{:.32}\") in the save - another "
                  "mod's record, not a rename (a rename keeps the second name {}): handed over", m.slot, m.folder,
                  held, reinterpret_cast<char*>(sr + kSecondName), m.name);
    const bool owned = marked && own_second;
    if (owned && renamed_mod) {
      // (the mod's update renamed it: the record takes the new names - a player's own full name stays)
      REXLOG_INFO("[svr2011] superstar mods: id {} ({}) - its update renamed it \"{:.32}\" -> \"{}\": its record and the "
                  "player's edits kept, the names updated", m.slot, m.folder, was_named, m.name);
      if (SameName(reinterpret_cast<char*>(sr + kFullName), was_named)) PutName(sr, kFullName, m.name);
      if (SameName(reinterpret_cast<char*>(sr + kShortName), was_named)) PutName(sr, kShortName, m.short_name);
      PutName(sr, kSecondName, m.name);
    }
    if (owned && !renamed_mod && FirstTime(fmt::format("renamed {} {:.32}", m.slot, reinterpret_cast<char*>(sr + kFullName))))
      REXLOG_INFO("[svr2011] superstar mods: id {} ({}) is named \"{:.32}\" in the save - renamed by the player, its "
                  "moves, entrance and edits kept", m.slot, m.folder, reinterpret_cast<char*>(sr + kFullName));
    if (same_name || owned) {
      if (g_save_loaded) SetOwned(m.slot);
      sr[kSelectable] = Selectable(m), sr[kDlc] = 1;
      OwnSelectTile(sr, br);  // (a save from before 2.0.5 has the base's)
      SetHeight(sr, br, m);
      static std::vector<std::pair<uint32_t, uint32_t>> told;  // (slot, its ratings when last logged)
      const uint32_t r = uint32_t(sr[0]) << 16 | sr[1] << 8 | sr[2];
      auto t = std::find_if(told.begin(), told.end(), [&](const auto& x) { return x.first == m.slot; });
      if (t == told.end() || t->second != r) {
        if (t == told.end()) told.push_back({m.slot, r});
        else t->second = r;
        REXLOG_INFO("[svr2011] superstar mods: id {} kept as loaded (ratings {} {} {} ...)", m.slot, sr[0], sr[1],
                    sr[2]);
      }
      UniverseBrand(sr, m);
      continue;  // (already: as set up, or from a save)
    }
    const std::string was(reinterpret_cast<char*>(sr + kFullName), 0,
                          strnlen(reinterpret_cast<char*>(sr + kFullName), kNameLen));
    // The slot changes hands (another mod's record there: its id given to this
    // one, slots.txt) - its profile, the moves and entrance a save kept for
    // the old mod, goes too: this mod's, as for a new slot. (A placeholder's
    // record, "0", comes with its blank profile: nothing to take back.)
    // (A placeholder record - "0", or "DLC <n>" on the DLC ids 59-69, which the game puts back at each CHAR/DAT
    // reload after a save load - is no other mod's: the profile there is the save's, the player's edits. 2.1.8
    // report a82070: mods on 59-65 lost their edited move-sets at every start.)
    if (!stale && !PlaceholderName(m.slot, was) && !IsBlank(m.slot, sp)) {
      std::memcpy(sp, bp, kProfileSize);
      svr2011::ThreadsSlots(sp, m.folder);
      SetOwnMoves(sp, m);
      SetEntranceMedia(sp, m, bp);
      g_handed[m.slot] = {svrfmt::Bytes(sp, sp + kProfileSize), kHandoverFrames};  // (RedoHandovers)
      REXLOG_INFO("[svr2011] superstar mods: profile {} -> id {} (the slot held \"{}\": its moves and entrance not "
                  "kept for {})", m.base, m.slot, was, m.name);
    }
    {
      // As it was before the game reloaded its records. A save loaded into
      // the slot brings its record AND profile: a removed mod's, when a new
      // mod has its id now (2.1.5 report: the new mod played with the deleted
      // one's moves and entrance - this record went back, the profile stayed).
      // The profile went back above; the record goes back here.
      const Kept* k = nullptr;
      for (const auto& x : g_kept)
        if (x.slot == m.slot && !x.record.empty()) k = &x;
      if (k) {
        std::memcpy(sr, k->record.data(), kRecordSize);
        for (uint32_t off : {kOwnId, kOwnId2, kSamePerson}) sr[off] = uint8_t(m.slot >> 8), sr[off + 1] = uint8_t(m.slot);
        OwnSelectTile(sr, br);
        SetHeight(sr, br, m);
        UniverseBrand(sr, m);
        if (g_save_loaded) SetOwned(m.slot);
        continue;
      }
    }
    std::memcpy(sr, br, kRecordSize);
    OwnSelectTile(sr, br);
    PutName(sr, kFullName, m.name);
    PutName(sr, kSecondName, m.name);
    PutName(sr, kShortName, m.short_name);
    sr[kSelectable] = Selectable(m);
    sr[kDlc] = 1;
    for (uint32_t off : {kOwnId, kOwnId2, kSamePerson}) sr[off] = uint8_t(m.slot >> 8), sr[off + 1] = uint8_t(m.slot);
    SetSigns(sr, br, m);
    for (int k = 0; k < 7; ++k)  // (its attributes: +0..+6 and the copy at +8)
      if (m.ratings[k] > 0) sr[k] = sr[8 + k] = uint8_t(m.ratings[k]);
    if (!m.abilities.empty())
      for (uint32_t k = 0; k < 8; ++k) sr[kAbilities + k] = k < m.abilities.size() ? m.abilities[k] : 0;
    SetHeight(sr, br, m);
    UniverseBrand(sr, m);

    // test aid: SVR2011_TEST_STAR_EDIT=<id> - that mod's ratings set to 20 (as
    // an edit made in the game would), to see them kept through a save
    if (const char* e = std::getenv("SVR2011_TEST_STAR_EDIT"); e && uint32_t(std::atoi(e)) == m.slot)
      for (uint32_t i = 0; i < 15; ++i) sr[i] = i == 7 ? sr[i] : 20;
    REXLOG_INFO("[svr2011] superstar mods: record {} -> id {} ({}; was \"{}\")", m.base, m.slot, m.name, was);
    if (g_save_loaded) SetOwned(m.slot);  // (the mod's record from here: a later rename keeps it its)
  }
  RedoHandovers(base, false);
  PutBackEntries(base);
}

// `frame`: called once a frame (the watch counts down); else from a load or before a match.
void RedoHandovers(uint8_t* base, bool frame) {
  std::lock_guard<std::recursive_mutex> apply_lock(g_apply_mutex);  // (shared with the other thread: g_apply_mutex)
  for (const auto& m : g_mods) {
    const auto h = g_handed.find(m.slot);
    if (h == g_handed.end()) continue;
    const uint32_t bi = svr2011::RosterIndex(base, m.base), si = svr2011::RosterIndex(base, m.slot);
    if (bi >= 512 || si >= 512 || bi == si) continue;
    uint8_t* sp = base + svr2011::RosterEntry(kProfiles, kProfileSize, si);
    const uint8_t* bp = base + svr2011::RosterEntry(kProfiles, kProfileSize, bi);
    if (std::memcmp(sp, h->second.given.data(), kProfileSize)) {
      // (the save's profile for the slot, written after the handover: this mod's again - once)
      const int movie = sp[kEntrance + kMovie] << 8 | sp[kEntrance + kMovie + 1];
      const int entrance = sp[kEntrance + 0x14] << 8 | sp[kEntrance + 0x15];
      std::memcpy(sp, bp, kProfileSize);
      svr2011::ThreadsSlots(sp, m.folder);
      SetOwnMoves(sp, m);
      SetEntranceMedia(sp, m, bp);
      REXLOG_INFO("[svr2011] superstar mods: id {} - the save wrote the old mod's profile (entrance {}, movie {}) "
                  "after the handover: {}'s again (entrance {}, movie {})", m.slot, entrance, movie, m.name,
                  sp[kEntrance + 0x14] << 8 | sp[kEntrance + 0x15], sp[kEntrance + kMovie] << 8 | sp[kEntrance + kMovie + 1]);
      g_handed.erase(h);
      continue;
    }
    if (frame && --h->second.frames <= 0) g_handed.erase(h);
  }
}

// CHAR/PRO loaded: each slot's blank profile (before ApplyRecords).
// After a CHAR/PRO load: what the loader wrote into a mod's slot (changed
// from `before`) is a placeholder version of that slot - kept, unless known.
void RecordBlanks(uint8_t* base, const std::vector<svrfmt::Bytes>& before) {
  std::lock_guard lock(g_slots_mutex);
  for (size_t i = 0; i < g_mods.size() && i < before.size(); ++i) {
    const auto& m = g_mods[i];
    const uint32_t si = svr2011::RosterIndex(base, m.slot);
    if (si >= 512 || before[i].empty()) continue;
    const uint8_t* sp = base + svr2011::RosterEntry(kProfiles, kProfileSize, si);
    if (!std::memcmp(sp, before[i].data(), kProfileSize)) continue;  // (not rewritten)
    int n = 0;
    bool known = false;
    for (const auto& b : g_blank)
      if (b.first == m.slot) ++n, known |= !std::memcmp(sp, b.second.data(), kProfileSize);
    if (known) continue;
    g_blank.push_back({m.slot, svrfmt::Bytes(sp, sp + kProfileSize)});
    REXLOG_INFO("[svr2011] superstar mods: id {} placeholder profile #{} recorded", m.slot, n + 1);
  }
}

void KeepBlankProfiles(uint8_t* base) {
  std::lock_guard lock(g_slots_mutex);
  for (const auto& m : g_mods) {
    bool have = false;
    for (const auto& b : g_blank) have |= b.first == m.slot;
    const uint32_t si = svr2011::RosterIndex(base, m.slot);
    if (have || si >= 512) continue;
    const uint8_t* sp = base + svr2011::RosterEntry(kProfiles, kProfileSize, si);
    g_blank.push_back({m.slot, svrfmt::Bytes(sp, sp + kProfileSize)});
  }
}

// ---- The "MODDED" badge
// The select screen's panel shows a DLC-flagged character with the
// "DOWNLOADABLE CONTENT" badge (layout node cursor+312, sub_82466830), the
// texture DLCtex01 (menuHD.pac MENx/CHSI, 7001; 256 x 64 DXT5, one per
// language). Mods are DLC-flagged, so the same badge shows; while a panel
// hovers a mod, that texture's pixels (in guest memory, 16-bit words swapped)
// say "MODDED" (tools/make_modded_badge.py) and go back for real DLC. Both
// panels share the texture: while one shows a real DLC character (British
// Bulldog...), it stays the DLC badge and a mod's panel shows no badge (a mod
// on the other side made the DLC character "MODDED").
const uint8_t kModdedRgba[] = {
#include "modded_badge.inc"
};
constexpr uint32_t kBadgeW = 256, kBadgeH = 64;
constexpr uint32_t kBadgeCaller = 0x82466E40;  // sub_82466830: sub_828B6CD0(id) at the badge
constexpr uint32_t kCaePickCaller = 0x824633CC;  // sub_82463090 state 14: sub_828B6CD0(id) - downloaded: easy editor

struct Badge {
  svrfmt::Bytes data;  // swapped as in memory
  size_t sig = 0;      // a distinctive 64 bytes in it
};
std::vector<Badge> g_badges;  // [0]: MODDED, then the originals
std::mutex g_badge_mutex;
// select screen cursor -> what its panel shows: 0 no badge, 1 a mod, 2 real DLC
std::vector<std::pair<uint32_t, int>> g_panel_mod;
int64_t g_badge_seen = 0;                            // last panel update (a select screen is up)
bool g_badge_thread = false;

svrfmt::Bytes Swap16(const uint8_t* p, size_t n) {
  svrfmt::Bytes o(p, p + n);
  for (size_t i = 0; i + 1 < n; i += 2) std::swap(o[i], o[i + 1]);
  return o;
}

size_t Signature(const svrfmt::Bytes& d) {
  for (size_t at = 0; at + 64 <= d.size(); at += 64) {
    int distinct = 0;
    for (int i = 0; i < 4; ++i) {
      bool seen = false;
      for (int j = 0; j < i; ++j) seen |= !std::memcmp(&d[at + i * 16], &d[at + j * 16], 16);
      distinct += !seen;
    }
    if (distinct >= 4) return at;
  }
  return 0;
}

// The originals from menuHD.pac (MENU, MENF, MENG, MENI, MENE: CHSI) and MODDED.
void LoadBadges() {
  FILE* f = std::fopen((g_game / "pac" / "menu" / "menuHD.pac").string().c_str(), "rb");
  if (!f) return;
  svrfmt::Bytes toc(0x4000);
  if (std::fread(toc.data(), 1, toc.size(), f) != toc.size() || std::memcmp(toc.data(), "EPAC", 4)) {
    std::fclose(f);
    return;
  }
  auto le32 = [&](size_t p) { return uint32_t(toc[p]) | toc[p + 1] << 8 | toc[p + 2] << 16 | uint32_t(toc[p + 3]) << 24; };
  std::vector<svrfmt::Bytes> found;
  for (size_t p = 0x800; p + 12 <= 0x4000;) {
    if (!le32(p)) break;
    const uint32_t cnt = le32(p + 4) / 3;
    p += 12;
    for (uint32_t i = 0; i < cnt && p + 12 <= 0x4000; ++i, p += 12) {
      if (std::memcmp(&toc[p], "CHSI", 4)) continue;
      svrfmt::Bytes e(size_t(le32(p + 8)) * 0x100);
      std::fseek(f, long(0x4000 + size_t(le32(p + 4)) * 0x800), SEEK_SET);
      if (std::fread(e.data(), 1, e.size(), f) != e.size()) continue;
      std::vector<svrfmt::PachEntry> pe;
      if (!svrfmt::PachRead(e, pe)) continue;
      for (const auto& x : pe) {
        std::vector<svrfmt::BundleTexture> texs;
        if (!svrfmt::BundleRead(svrfmt::Unpack(x.data), texs)) continue;
        for (const auto& t : texs)
          if (t.name == "DLCtex01" && t.data.size() == 128 + kBadgeW * kBadgeH) found.push_back(t.data);
      }
    }
  }
  std::fclose(f);
  if (found.empty()) return;
  svrfmt::Image img;
  img.w = kBadgeW, img.h = kBadgeH;
  img.rgba.assign(kModdedRgba, kModdedRgba + sizeof kModdedRgba);
  const svrfmt::Bytes dds = svrfmt::DdsEncode(img, svrfmt::DxtFormat::kDxt5, false);
  g_badges.push_back({Swap16(dds.data() + 128, kBadgeW * kBadgeH), 0});
  for (const auto& o : found) {
    Badge b{Swap16(o.data() + 128, kBadgeW * kBadgeH), 0};
    b.sig = Signature(b.data);
    g_badges.push_back(std::move(b));
  }
  REXLOG_INFO("[svr2011] superstar mods: badge ({} languages)", found.size());
}

using svr2011::NowMs;

bool Committed(uint32_t at) {
  auto* heap = g_memory->LookupHeap(at);
  rex::memory::HeapAllocationInfo info{};
  return heap && heap->QueryRegionInfo(at & ~0xFFFu, &info) && info.region_size &&
         (info.state & rex::memory::kMemoryAllocationCommit) && (info.protect & rex::memory::kMemoryProtectRead);
}

// Which badge the texture at guest holds (-1: none of them).
int BadgeAt(uint8_t* b, uint32_t guest) {
  if (!guest || !Committed(guest) || !Committed(guest + kBadgeW * kBadgeH - 1)) return -1;
  for (size_t i = 0; i < g_badges.size(); ++i)
    if (!std::memcmp(b + guest, g_badges[i].data.data(), g_badges[i].data.size())) return int(i);
  return -1;
}

void BadgeLoop() {
  rex::thread::set_current_thread_name("superstar badges");
  uint32_t guest = 0;
  int original = 1;  // the language's original there
  int64_t last_scan = 0;
  int scans = 0;  // this visit of the select screen
  for (;;) {
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    bool want = false, active;
    {
      std::lock_guard lock(g_badge_mutex);
      active = NowMs() - g_badge_seen < 5000;
      if (!active) g_panel_mod.clear(), scans = 0;
      bool dlc = false;
      for (const auto& p : g_panel_mod) want |= p.second == 1, dlc |= p.second == 2;
      want = want && !dlc;
    }
    uint8_t* b = g_memory->virtual_membase();
    int now = BadgeAt(b, guest);
    if (now < 0) guest = 0;
    if (!guest) {
      if (!active || scans >= 10 || NowMs() - last_scan < 1000) continue;
      last_scan = NowMs();
      ++scans;
      const auto scan_t0 = std::chrono::steady_clock::now();
      // (the menu textures: physical memory, seen at 0xE0000000+ in the
      // VS screen search; then the other views)
      for (uint64_t lo : {0xE0000000ull, 0xA0000000ull}) {
        const uint64_t hi = lo == 0xE0000000ull ? 0xFFFF0000ull : 0xE0000000ull;
        for (uint64_t at = lo; at < hi && !guest;) {
          auto* heap = g_memory->LookupHeap(uint32_t(at));
          rex::memory::HeapAllocationInfo info{};
          if (!heap || !heap->QueryRegionInfo(uint32_t(at) & ~0xFFFu, &info) || !info.region_size) {
            at = (at & ~0xFFFull) + 0x10000;
            continue;
          }
          const uint64_t end = std::min<uint64_t>(uint64_t(info.base_address) + info.region_size, hi);
          // (a texture's base is 4 KB aligned - the GPU's fetch constant holds it in 4 KB units: only page starts
          // are tried, each badge's signature bytes at its place there - 256 times fewer compares than every 16
          // bytes, which held a core for seconds through a match's load)
          if ((info.state & rex::memory::kMemoryAllocationCommit) && (info.protect & rex::memory::kMemoryProtectRead))
            for (uint64_t t = (at + 0xFFF) & ~0xFFFull; t < end && !guest; t += 0x1000)
              for (size_t i = 0; i < g_badges.size(); ++i) {
                const auto& g = g_badges[i];
                if (t + g.sig + 64 > end || std::memcmp(b + t + g.sig, g.data.data() + g.sig, 64)) continue;
                if (BadgeAt(b, uint32_t(t)) == int(i)) {
                  guest = uint32_t(t);
                  break;
                }
              }
          at = std::max<uint64_t>(end, at + 0x1000);
        }
        if (guest) break;
      }
      if (!guest) continue;
      now = BadgeAt(b, guest);
      REXLOG_INFO("[svr2011] superstar mods: badge texture at {:08X} (scan {} of this select screen, {} ms)", guest, scans,
                  std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - scan_t0).count());
    }
    if (now > 0) original = now;
    const int target = want ? 0 : original;
    if (now != target) std::memcpy(b + guest, g_badges[target].data.data(), g_badges[target].data.size());
  }
}

// -- Staff mods: the referee and the ring announcer an arena brings ----------------------------------------------
//
// Mods\Staff\<folder>: manifest.txt (type=staff, role=referee | ring_announcer, name=) and ch.pac (a character model
// pac, as a superstar mod's). The match keeps the role's own id - referee 255 (people slot 6, sub_825BB8B0), ring
// announcer 187 / 188 (sub_827556B0 by the arena's brand) - and only its model changes: the lookup of EMD/<id>00 is
// answered with the staff mod's model (KeyAlias), when the match's arena mod names it (manifest referee= /
// ring_announcer=, a staff folder). Nothing in the rosters, the saves or the simulation changes (online-safe).
// The model: the mod's attire 1 (EMD entry kind 2) renamed to EMD/<key>00 in Mods\SuperstarOverlay\st<key>.pac
// (key 1000 + n: outside the superstar keys and the game's ids; a staff model has no select renders).
// Commentators (ids 150 / 153: a seated desk model, EMD kind 6) are not served: no superstar model fits them.
struct StaffMod {
  std::string folder, name, role;
  uint32_t key = 0;
};
std::vector<StaffMod> g_staff;
constexpr uint32_t kFirstStaffKey = 1000, kLastStaffKey = 1999;

// The kind of the pac's attire-1 body model: '2' (a superstar's, "<id>02") or else '0' (a stock referee's or
// announcer's, "<id>00"); its EMD entry's size in *bytes (0: none).
char StaffBodyKind(const svrfmt::Bytes& d, uint32_t* bytes) {
  std::vector<svrfmt::EpacRow> rows;
  *bytes = 0;
  if (d.size() < 0x4000 || !svrfmt::EpacTable(svrfmt::Bytes(d.begin(), d.begin() + 0x4000), d.size(), rows)) return 0;
  for (const char want : {'2', '0'})
    for (const auto& r : rows)
      if (r.group.rfind("EMD", 0) == 0 && r.name.size() == 8 && r.name[6] == '0' && r.name[7] == want) {
        *bytes = r.size;
        return want;
      }
  return 0;
}

// The pac's attire-1 body model (StaffBodyKind) as EMD/<key>00; every other EMD entry out of the way (999999).
bool RenameStaffModel(svrfmt::Bytes& d, uint32_t key) {
  if (d.size() < 0x4000 || std::memcmp(d.data(), "EPK8", 4)) return false;
  uint32_t bytes = 0;
  const char kind = StaffBodyKind(d, &bytes);
  if (!kind) return false;
  char b[8];
  std::snprintf(b, sizeof b, "%06u", key);
  int n = 0;
  for (size_t p = 0x800; p + 12 <= 0x4000;) {
    if (!std::memcmp(&d[p], "\0\0\0\0", 4)) break;
    const bool emd = !std::memcmp(&d[p], "EMD ", 4);
    const uint32_t entries = (uint32_t(d[p + 4]) | uint32_t(d[p + 5]) << 8) / 4;
    p += 12;
    for (uint32_t k = 0; k < entries && p + 16 <= 0x4000; ++k, p += 16) {
      if (!emd || !std::all_of(&d[p], &d[p + 8], [](uint8_t c) { return c >= '0' && c <= '9'; })) continue;
      const bool body = d[p + 6] == '0' && d[p + 7] == kind && !n;
      std::memcpy(&d[p], body ? b : "999999", 6);
      if (body) d[p + 7] = '0', ++n;
    }
  }
  return n > 0;
}

std::string ManifestKey(const std::string& text, const char* key) {
  const std::string k = std::string(key) + "=";
  for (size_t at = 0; at < text.size();) {
    size_t e = text.find('\n', at);
    if (e == std::string::npos) e = text.size();
    std::string l = text.substr(at, e - at);
    while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
    if (!l.compare(0, k.size(), k)) return l.substr(k.size());
    at = e + 1;
  }
  return {};
}

// At start-up, before the overlay is mounted: each staff mod's model into the overlay, with its key.
void LoadStaffMods() {
  std::error_code ec;
  const fs::path dir = g_game / "Mods" / "Staff", ov = g_game / "Mods" / "SuperstarOverlay";
  // (the staff models written by an earlier start - st1000.pac .. st1999.pac: those this run doesn't write again are
  // removed after the loop, so an uninstalled or renumbered staff mod leaves no stale model in the overlay)
  std::set<std::string> stale;
  for (const auto& e : fs::directory_iterator(ov, ec)) {
    const std::string n = e.path().filename().string();
    unsigned k = 0;
    if (n.size() == 10 && std::sscanf(n.c_str(), "st%4u.pac", &k) == 1 && k >= kFirstStaffKey && k <= kLastStaffKey)
      stale.insert(n);
  }
  auto sweep = [&] {
    for (const auto& n : stale) {
      std::error_code rc;
      if (fs::remove(ov / n, rc)) REXLOG_INFO("[svr2011] staff mods: {} removed (no staff mod has that key now)", n);
    }
  };
  if (svr2011::NoMods() || !fs::is_directory(dir, ec)) {
    sweep();
    return;
  }
  std::vector<fs::path> folders;
  for (const auto& e : fs::directory_iterator(dir, ec))
    if (e.is_directory(ec) && e.path().filename().string()[0] != '.' && !fs::exists(e.path() / "disabled", ec))
      folders.push_back(e.path());
  std::sort(folders.begin(), folders.end());
  fs::create_directories(ov, ec);
  uint32_t key = kFirstStaffKey;
  for (const auto& f : folders) {
    svrfmt::Bytes man;
    if (!svrfmt::ReadFile((f / "manifest.txt").string(), man)) continue;
    const std::string text(man.begin(), man.end());
    StaffMod s;
    s.folder = f.filename().string();
    s.name = ManifestKey(text, "name");
    s.role = ManifestKey(text, "role");
    if (ManifestKey(text, "type") != "staff") continue;
    if (s.role != "referee" && s.role != "ring_announcer") {
      REXLOG_WARN("[svr2011] staff mods: {}: role '{}' - only referee and ring_announcer are served, left out", s.folder,
                  s.role);
      continue;
    }
    if (key > kLastStaffKey) break;
    svrfmt::Bytes ch;
    uint32_t body = 0;
    if (!svrfmt::ReadFile((f / "ch.pac").string(), ch) || !StaffBodyKind(ch, &body)) {
      REXLOG_WARN("[svr2011] staff mods: {}: ch.pac is not a character model pac with an attire 1 body model - left out",
                  s.folder);
      continue;
    }
    // (the role's own small model window - svrfmt/staff_limits.h: a bigger model crashed the match load)
    if (const uint32_t max = svrfmt::StaffBodyMax(s.role.c_str()); body > max) {
      REXLOG_WARN("[svr2011] staff mods: {}: its model is {} KB, the {} takes {} KB at most (the game's own model's size) "
                  "- left out (the Mod Maker's Reduce detail can bring it down)", s.folder, body / 1024, s.role,
                  max / 1024);
      continue;
    }
    if (!RenameStaffModel(ch, key)) {
      REXLOG_WARN("[svr2011] staff mods: {}: its model couldn't be renamed - left out", s.folder);
      continue;
    }
    char nm[32];
    std::snprintf(nm, sizeof nm, "st%04u.pac", key);
    if (!svrfmt::WriteFile((ov / nm).string(), ch)) continue;
    stale.erase(nm);
    svr2011::AddOverlayMount(nm);
    s.key = key++;
    REXLOG_INFO("[svr2011] staff mods: {} ({}) as {} - key {}", s.name.empty() ? s.folder : s.name, s.folder, s.role,
                s.key);
    g_staff.push_back(std::move(s));
  }
  sweep();
}

// The staff key that answers a role's model lookup (EMD/<id><kind>): the match's arena mod names a staff folder for
// that role; 0 when none (the game's own).
uint32_t StaffKeyFor(uint32_t id, uint32_t kind) {
  if (g_staff.empty() || kind != 0) return 0;
  const char* role = id == 255 ? "referee" : id == 187 || id == 188 ? "ring_announcer" : nullptr;
  if (!role) return 0;
  // (Extra Universe Mode: a custom show's own staff on its day come first - EXTRA_UNIVERSE.md 41 - then the arena mod's)
  std::string want = svr2011::ExtraUniverseStaff(role);
  const char* whose = "show";
  if (want.empty()) {
    const std::string manifest = svr2011::ArenaModManifest();
    if (manifest.empty()) return 0;
    want = ManifestKey(manifest, role);
    whose = "arena";
  }
  if (want.empty()) return 0;
  // (each line once per role and choice: lookups come from more than one loader thread, so the last line said is
  // kept under a lock)
  static std::mutex said_mutex;
  static std::string said[2];
  auto once = [&](const std::string& line) {
    std::lock_guard lock(said_mutex);
    std::string& last = said[id == 255 ? 0 : 1];
    if (last == line) return false;
    last = line;
    return true;
  };
  for (int pass = 0; pass < 2; ++pass) {
    for (const auto& s : g_staff)
      if (s.folder == want && s.role == role) {
        if (once(std::string(whose) + "=" + s.folder))
          REXLOG_INFO("[svr2011] staff mods: the {}'s {} is {} (model EMD/{:06}00 for id {})", whose, role,
                      s.name.empty() ? s.folder : s.name, s.key, id);
        return s.key;
      }
    const bool from_show = std::string(whose) == "show";
    if (once(std::string(whose) + ":missing=" + want))
      REXLOG_WARN("[svr2011] staff mods: the {} names {}={}, which isn't installed (or isn't a {}) - {}", whose, role, want,
                  role, from_show ? "the arena's, else the game's own" : "the game's own");
    if (!from_show) break;
    // (the show's staff mod is gone: the arena mod's choice, as if the show named none)
    const std::string manifest = svr2011::ArenaModManifest();
    want = manifest.empty() ? std::string() : ManifestKey(manifest, role);
    whose = "arena";
    if (want.empty()) break;
  }
  return 0;
}

}  // namespace

// The installed staff mods of a role (folder, name) - for Extra Universe Mode's REFEREE / RING ANNOUNCER rows.
std::vector<std::pair<std::string, std::string>> svr2011::StaffModsOf(const std::string& role) {
  std::vector<std::pair<std::string, std::string>> out;
  for (const auto& s : g_staff)
    if (s.role == role) out.emplace_back(s.folder, s.name.empty() ? s.folder : s.name);
  return out;
}
namespace {

}  // namespace

// CREATE AN ENTRANCE, ADVANCED CREATION of a superstar without a created entrance: the editor's block
// (sub_82879AF8) gets the created flag and five scene parts from his default template, looked up by id
// (sub_82883A10(list, id); none: a generic one whose parts name no scene - the entrance manager then had no
// entrant, the scene ended and the editor backed out to the menu). A mod: its own entrance's template, else
// its base's.
constexpr uint32_t kCaeTemplateCaller = 0x82879CF4;
REX_EXTERN(__imp__sub_82883A10);
REX_HOOK_RAW(sub_82883A10) {
  const Mod* m = uint32_t(ctx.lr) == kCaeTemplateCaller ? ModOf(ctx.r4.u32) : nullptr;
  if (!m) {
    __imp__sub_82883A10(ctx, base);
    return;
  }
  const auto in = ctx;
  for (const int id : {m->entrance, int(m->base)}) {
    if (id <= 0) continue;
    ctx = in;
    ctx.r4.u64 = uint32_t(id);
    __imp__sub_82883A10(ctx, base);
    if (ctx.r3.u32) {
      REXLOG_INFO("[svr2011] create an entrance: {} starts from the scene template of {}", m->name, id);
      return;
    }
  }
  ctx = in;
  __imp__sub_82883A10(ctx, base);
}

// ... and its music, movie and entrance numbers from his defaults (sub_828C3318(out, id): the profile's default
// copy, entrance block +0x04..+0x0C, out = {entrance, champion, movie, music, multi-title}) - a mod's are the
// base's there: its own (the profile's current ones) instead.
constexpr uint32_t kCaeDefaultsCallers[] = {0x82879C28, 0x82879C84};
REX_EXTERN(__imp__sub_828C3318);
REX_HOOK_RAW(sub_828C3318) {
  const uint32_t out = ctx.r3.u32, id = ctx.r4.u32, lr = uint32_t(ctx.lr);
  __imp__sub_828C3318(ctx, base);
  if (lr != kCaeDefaultsCallers[0] && lr != kCaeDefaultsCallers[1]) return;
  const uint32_t si = id < 512 ? svr2011::RosterIndex(base, id) : 512;
  if (!out || si >= 512 || !ModOf(id)) return;
  const uint8_t* e = base + svr2011::RosterEntry(kProfiles, kProfileSize, si) + kEntrance;
  std::memcpy(base + out + 0, e + 0x14, 2);  // entrance
  std::memcpy(base + out + 2, e + 0x16, 2);  // champion
  std::memcpy(base + out + 4, e + kMovie, 2);
  std::memcpy(base + out + 6, e + kMusic, 2);
  std::memcpy(base + out + 8, e + 0x18, 2);  // multi-title
}

// CREATE AN ENTRANCE backing out to its menu says nothing on screen and left nothing in the log (report a81bee): the
// superstar is picked, the game asks for his entrance scene at once (EntranceFallback, cae_mod_motions.cpp) - or it
// never does and the next thing is the menu's load. That's logged with what the mod asks for.
// (test aid: SVR2011_TEST_CAE_BACKOUT=1 - a scene asked for doesn't count, so leaving the editor logs the line)
namespace {
constexpr uint32_t kNoPick = ~0u;  // (0 is a superstar: the Created Superstar in save slot 0)
std::atomic<uint32_t> g_cae_picked{kNoPick};
std::atomic<int64_t> g_cae_picked_at{0};
}  // namespace
namespace svr2011 {
void CaePicked(uint32_t id) {
  g_cae_picked_at = std::chrono::steady_clock::now().time_since_epoch().count();
  g_cae_picked = id;
}
void CaeSceneAsked() {
  static const bool test = std::getenv("SVR2011_TEST_CAE_BACKOUT") != nullptr;
  if (!test) g_cae_picked = kNoPick;
}
void CaeMenuLoads() {
  const uint32_t id = g_cae_picked.exchange(kNoPick);
  if (id == kNoPick) return;
  const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch() -
                                                    std::chrono::steady_clock::duration(g_cae_picked_at.load())).count();
  const Mod* m = ModOf(id);
  if (!m) {
    REXLOG_WARN("[svr2011] create an entrance: backed out of id {} after {:.1f} s - its entrance scene never started (not a mod)", id, secs);
    return;
  }
  const char* why = m->entrance <= 0                         ? "no entrance= of its own, its base's scene never started"
                    : !EntranceScriptExists(m->entrance) ? "its entrance has no script, and its scene never started"
                                                             : "its entrance has a script, but its scene never started";
  REXLOG_WARN("[svr2011] create an entrance: backed out of {} ({}, id {}, base {}) after {:.1f} s - {} (entrance {}, movie {}, music {})",
              m->name, m->folder, id, int(m->base), secs, why, m->entrance, m->movie, m->music);
}
}  // namespace svr2011

// The select screen's panel: "is it DLC" for the badge (r26: the id; r31:
// the cursor).
REX_EXTERN(__imp__sub_828B6CD0);
REX_HOOK_RAW(sub_828B6CD0) {
  // A move-set applied to a superstar - Community Creations' download (sub_82519C60 -> sub_82B94DF0(move-set, id,
  // flag)) - goes into his profile only if he is "downloaded" (this check, at 0x82B94E5C) or created. Its bound stops
  // at 321 before reading the record, so for big roster's mods on ids 322-511 the apply returned at once: the
  // move-set never reached them (report d0b746: "can't add movesets from community creations to them"). Below 322
  // every mod's record is flagged downloaded; a big-roster mod is answered the same here. The profile and record
  // the apply then uses (sub_828B6938, sub_8257AF18) are big roster's for those ids. Test aid
  // SVR2011_TEST_CC_APPLY_STOCK=1: the game's own answer (a before / after comparison).
  constexpr uint32_t kCcApplyCaller = 0x82B94E60;
  if (uint32_t(ctx.lr) == kCcApplyCaller && ctx.r3.u32 >= 322 && ctx.r3.u32 < svr2011::kMaxIds &&
      svr2011::BigRosterOn() && ModOf(ctx.r3.u32) && !std::getenv("SVR2011_TEST_CC_APPLY_STOCK")) {
    static std::atomic<int> told{0};
    if (told.fetch_add(1) < 8)
      REXLOG_INFO("[svr2011] superstar mods: a move-set applied to {} (id {}, past 321): a downloaded superstar",
                  ModOf(ctx.r3.u32)->name, ctx.r3.u32);
    ctx.r3.u64 = 1;
    return;
  }
  // CREATE AN ENTRANCE: the superstar picked (select screen state 14, sub_82463090) goes to the EASY / ADVANCED
  // popup unless he is "downloaded" - then straight to the easy editor (state 23). Mods sit on downloaded slots,
  // and the user asked for ADVANCED on the real DLC superstars too: none counts as downloaded here.
  if (uint32_t(ctx.lr) == kCaePickCaller) {
    svr2011::CaePicked(ctx.r3.u32);
    __imp__sub_828B6CD0(ctx, base);
    if (ctx.r3.u32) {
      static bool told = false;
      if (!told) {
        told = true;
        REXLOG_INFO("[svr2011] create an entrance: ADVANCED CREATION offered for downloaded superstars too");
      }
      ctx.r3.u64 = 0;
    }
    return;
  }
  if (uint32_t(ctx.lr) != kBadgeCaller || g_badges.empty()) {
    __imp__sub_828B6CD0(ctx, base);
    return;
  }
  const uint32_t cursor = SVR_CALLER_NV(ctx, r31);
  const bool mod = ModOf(ctx.r3.u32) != nullptr, high = ctx.r3.u32 >= 322;
  __imp__sub_828B6CD0(ctx, base);
  if (mod && high) ctx.r3.u64 = 1;  // (big roster's mods: the game says no to every id from 322 - report 4f149c)
  const int shows = !ctx.r3.u32 ? 0 : mod ? 1 : 2;
  std::lock_guard lock(g_badge_mutex);
  g_badge_seen = NowMs();
  bool found = false, other_dlc = false;
  for (auto& p : g_panel_mod) {
    if (p.first == cursor) p.second = shows, found = true;
    else other_dlc |= p.second == 2;
  }
  if (!found) g_panel_mod.push_back({cursor, shows});
  if (shows == 1 && other_dlc) ctx.r3.u64 = 0;  // (the texture is the DLC badge now: none on the mod)
  if (!g_badge_thread) {
    g_badge_thread = true;
    std::thread(BadgeLoop).detach();
  }
}

// The DLC tile's list filter (sub_8244A128(screen, id): DLC-flagged,
// selectable, owned): mods are in the EXTRA list instead.
REX_EXTERN(__imp__sub_8244A128);
REX_HOOK_RAW(sub_8244A128) {
  if (ModOf(ctx.r4.u32)) {
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_8244A128(ctx, base);
}

// Test aid: SVR2011_TEST_VFS_LOG=1 logs each virtual file lookup that finds
// nothing (sub_826B87B0(vfs, "/TYPE/NAME", out)), once per name.
// A mod superstar's model and select renders, asked for by the id it holds (EMD/%06d%02d: id, attire*10 + kind;
// SSFA/B/C/%04d: attire*1000 + id; with or without a leading /): its overlay entries are stamped with its key
// (Mod::key), so the name asked for becomes the key's - the guest copy of the new name, or 0.
uint32_t g_key_names = 0;  // guest: 32 x 64 bytes, used in turn (lookups come from two threads)
std::atomic<uint32_t> g_key_next{0};
uint32_t KeyAlias(uint8_t* base, const char* n) {
  const char* p = n[0] == '/' ? n + 1 : n;
  char out[64];
  unsigned v = 0, kind = 0;
  const Mod* m = nullptr;
  // Test aid: SVR2011_TEST_EMD_ASK=<name>=<name> (8 digits each, e.g. 00016102=00016300): that model is asked for
  // under the other name - an empty pool id's model in a match. SVR2011_TEST_EMD_STANDIN_OFF=1: no stand-in (the crash).
  static const std::string ask = [] { const char* e = std::getenv("SVR2011_TEST_EMD_ASK"); return std::string(e ? e : ""); }();
  static const bool standin_off = std::getenv("SVR2011_TEST_EMD_STANDIN_OFF") != nullptr;
  char asked[16];
  if (ask.size() == 17 && !std::strncmp(p, "EMD/", 4) && !ask.compare(0, 8, p + 4, strnlen(p + 4, 12))) {
    std::snprintf(asked, sizeof asked, "EMD/%s", ask.c_str() + 9);
    p = asked;
  }
  uint32_t staff = 0;  // (a staff mod in that role, named by the match's arena mod: its model - StaffKeyFor)
  if (!std::strncmp(p, "EMD/", 4) && strnlen(p, 16) == 12 && std::sscanf(p + 4, "%6u%2u", &v, &kind) == 2 &&
      (staff = StaffKeyFor(v, kind)) != 0) {
    std::snprintf(out, sizeof out, "%.*sEMD/%06u00", int(p - n), n, staff);
  } else if (!std::strncmp(p, "EMD/", 4) && strnlen(p, 16) == 12 && std::sscanf(p + 4, "%6u%2u", &v, &kind) == 2) {
    m = ModOf(v);
    // A pool id with no mod on it has no model in any pac (a save can still name one, from a mod since removed: report
    // 11ffd2 '/EMD/00016300', every start). The loader then opens a null pac name (sub_826A1D38's request +72) and
    // crashes in sub_826BB8A0; a failed open only retries, so the name is answered here: the model a match would use
    // for the disc's own first superstar. (Other kinds - 4 gear, 5, 6 - are optional: the game takes the miss.)
    // big_roster's ids count too, whether it is on or not; those from 400 can also be a mod's key, whose overlay
    // entries are real: left to the lookup.
    const bool empty_id = !m && (std::find(std::begin(kPool), std::end(kPool), v) != std::end(kPool) ||
                                 (v >= svr2011::kFirstHighId && v <= svr2011::kLastHighId &&
                                  std::none_of(g_mods.begin(), g_mods.end(), [v](const Mod& x) { return x.key == v; })));
    if (empty_id && !standin_off && (kind % 10 == 0 || kind % 10 == 2)) {
      static std::atomic<int> said{0};
      if (said++ < 8)
        REXLOG_WARN("[svr2011] superstar mods: '/EMD/{:06}{:02}' - no mod on id {}: the model of id 139 stands in", v, kind, v);
      std::snprintf(out, sizeof out, "%.*sEMD/00013902", int(n[0] == '/'), n);
    } else if (p == asked) {
      std::snprintf(out, sizeof out, "%.*s%s", int(n[0] == '/'), n, asked);
    } else {
      if (!m) return 0;
      // An attire the mod no longer has (removed in the Mod Maker, suggestion 04d611 - a save or a setup can still
      // pick it): the model is missing and the loader crashed in sub_826BB8A0, so attire 1's model stands in.
      unsigned k = kind;
      if (k % 10 == 2 && k / 10 >= m->attires) {
        k = 2;
        static std::atomic<int> said{0};
        if (said++ < 8)
          REXLOG_WARN("[svr2011] superstar mods: {} has no attire {} ({} attires): attire 1's model stands in", m->name,
                      kind / 10 + 1, m->attires);
      }
      if (m->key == v && k == kind) return 0;
      std::snprintf(out, sizeof out, "%.*sEMD/%06u%02u", int(p - n), n, m->key, k);
    }
  } else if (g_mods.empty()) {
    return 0;
  } else if (p[0] == 'S' && p[1] == 'S' && p[2] == 'F' && p[3] >= 'A' && p[3] <= 'C' && p[4] == '/' &&
             strnlen(p, 16) == 9 && std::sscanf(p + 5, "%4u", &v) == 1) {
    if (!(m = ModOf(v % 1000)) || m->key == v % 1000) return 0;
    std::snprintf(out, sizeof out, "%.*s%.5s%04u", int(p - n), n, p, v / 1000 * 1000 + m->key);
  } else {
    return 0;
  }
  if (!g_key_names && !(g_key_names = g_memory->SystemHeapAlloc(32 * 64, 0x10))) return 0;
  const uint32_t at = g_key_names + (g_key_next++ % 32) * 64;
  std::memcpy(base + at, out, std::strlen(out) + 1);
  return at;
}

REX_EXTERN(__imp__sub_826B87B0);
REX_HOOK_RAW(sub_826B87B0) {
  GuardArchives(base, ctx.r3.u32);  // (an archive whose table can't be read: out of the list, named once - 44d4c3)
  static const bool log = [] {
    const char* e = std::getenv("SVR2011_TEST_VFS_LOG");
    return e && *e == '1';
  }();
  // Superstar Threads' list with the mods' records (superstar_threads.h): asked for by another name
  if (const char* n = reinterpret_cast<const char*>(base + ctx.r4.u32); !std::strcmp(n, "/EDIT/SSTL") || !std::strcmp(n, "EDIT/SSTL"))
    svr2011::LogThreadsSlots(base);
  if (const uint32_t alias = svr2011::ThreadsAlias(reinterpret_cast<const char*>(base + ctx.r4.u32))) ctx.r4.u64 = alias;
  // the chosen VS screen style's theme (vs_styles.h): asked for by another name, as below
  if (const uint32_t alias = svr2011::VsStyleAlias(reinterpret_cast<const char*>(base + ctx.r4.u32))) ctx.r4.u64 = alias;
  // a new title's picture (title_new.h): its 5-digit render name, by the title pictures' overlay
  if (const uint32_t alias = svr2011::TitleArtAlias(reinterpret_cast<const char*>(base + ctx.r4.u32))) ctx.r4.u64 = alias;
  // an own belt on a borrowed id (title_new.h BeltLendAlias): the lender's SOBJ entry read as the own copy's
  if (const uint32_t alias = svr2011::BeltLendAlias(reinterpret_cast<const char*>(base + ctx.r4.u32))) ctx.r4.u64 = alias;
  // CAW parts from mods (caw_parts.h): the part lists and thumbnails with their records, by the overlay's names
  if (const uint32_t alias = svr2011::CawPartsAlias(reinterpret_cast<const char*>(base + ctx.r4.u32))) ctx.r4.u64 = alias;
  // a media mod's replacement (renders: media_mods.h) - the first match in
  // the archive list wins, so the game's own would: asked for by another name
  if (const uint32_t alias = svr2011::MediaAlias(reinterpret_cast<const char*>(base + ctx.r4.u32))) {
    ctx.r4.u64 = alias;
    if (log) {
      __imp__sub_826B87B0(ctx, base);
      REXLOG_INFO("[svr2011] media mods: {:.16} resolved {}", reinterpret_cast<const char*>(base + alias), ctx.r3.u32);
      return;
    }
  }
  // a superstar mod's model / renders: its key's entries (KeyAlias)
  else if (const uint32_t key = KeyAlias(base, reinterpret_cast<const char*>(base + ctx.r4.u32))) ctx.r4.u64 = key;
  // Test aid: SVR2011_TEST_VFS_TRACE=<text> - every lookup whose name holds that text: the result and the
  // out record's first 16 bytes (which archive answered), once per name and result
  static const std::string trace = [] { const char* e = std::getenv("SVR2011_TEST_VFS_TRACE"); return std::string(e ? e : ""); }();
  if (!trace.empty()) {
    const std::string nm(reinterpret_cast<const char*>(base + ctx.r4.u32), 0,
                         strnlen(reinterpret_cast<const char*>(base + ctx.r4.u32), 64));
    if (nm.find(trace) != std::string::npos) {
      const uint32_t out = ctx.r5.u32, caller = uint32_t(ctx.lr);
      std::string chain;  // (the callers above: the guest stack's back chain, the saved LR at frame - 8)
      for (uint32_t fr = ctx.r1.u32, k = 0; k < 6 && fr > 0x70000000u && fr < 0x80000000u; ++k) {
        fr = Rd32(base + fr);
        if (fr <= 0x70000000u || fr >= 0x80000000u) break;
        chain += fmt::format(" {:08X}", Rd32(base + fr - 8));
      }
      __imp__sub_826B87B0(ctx, base);
      std::string o;
      for (int i = 0; out && i < 16; ++i) o += fmt::format("{:02X}", base[out + i]);
      static std::mutex tm;
      static std::vector<std::string> told;
      const std::string k = nm + "|" + o;
      std::lock_guard lock(tm);
      if (std::find(told.begin(), told.end(), k) == told.end()) {
        told.push_back(k);
        REXLOG_INFO("[svr2011] vfs trace: {} -> {:08X} out {} (from {:08X}{})", nm, ctx.r3.u32, o, caller, chain);
      }
      return;
    }
  }
  if (!log) {
    const auto asked = ctx;
    __imp__sub_826B87B0(ctx, base);
    // (a part a saved CAW names that no pac has - its mod gone, or another machine's: that category's first)
    if (!ctx.r3.u32 && uint32_t(asked.lr) != 0x826A17FC)
      if (const uint32_t alias = svr2011::CawPartsMissing(reinterpret_cast<const char*>(base + asked.r4.u32))) {
        const auto lr = ctx.lr;
        ctx = asked;
        ctx.lr = lr;
        ctx.r4.u64 = alias;
        __imp__sub_826B87B0(ctx, base);
      }
    // (a modded cutscene's picture in Story Designer's lists: cutscene_mods.h)
    if (!ctx.r3.u32)
      if (const uint32_t alias = svr2011::ScenePictureMissing(reinterpret_cast<const char*>(base + asked.r4.u32))) {
        const auto lr = ctx.lr;
        ctx = asked;
        ctx.lr = lr;
        ctx.r4.u64 = alias;
        __imp__sub_826B87B0(ctx, base);
      }
    return;
  }
  const std::string name(reinterpret_cast<const char*>(base + ctx.r4.u32), 0,
                         strnlen(reinterpret_cast<const char*>(base + ctx.r4.u32), 64));
  const uint32_t caller = uint32_t(ctx.lr);
  __imp__sub_826B87B0(ctx, base);
  if (ctx.r3.u32) return;
  static std::mutex m;
  static std::vector<std::string> seen;
  std::lock_guard lock(m);
  if (std::find(seen.begin(), seen.end(), name) != seen.end()) return;
  seen.push_back(name);
  REXLOG_INFO("[svr2011] vfs miss: {} (from {:08X})", name, caller);
}

// ---- The name call
// The ring announcer and the commentary pick a Superstar's name call by its
// character id (scratchpad re_namecall): mod ids have none (the announcer's
// table says "dummy", the commentary banks don't exist). A mod gets its
// base's call, or (call=) a Created Superstar nickname, as a CAW's.
// Announcer: sub_825EA208(out, slot) fills {+0 id, +4 call index, ..., +20
// u16 nickname (read when +0 < 50)}.
// Test aid: SVR2011_TEST_NAMECALL=1 logs the announcer's ids, the commentary
// banks and the audio events posted ("Play_...").
bool NameCallLog() {
  static const bool on = [] {
    const char* e = std::getenv("SVR2011_TEST_NAMECALL");
    return e && *e == '1';
  }();
  return on;
}
// The announcer's name table (from sound.pac): 45 categories of 64-byte
// event names ("RA_JR_SSP_<NAME>_0"); T = *(*(0x82EC4C18) + 32) + 4, count
// of category c at T+420+c*8, its names at *(T+424+c*8). Categories 2, 4, 5,
// 8, 40, 41, 42 are by character id ("dummy" for the mods' ids).
constexpr uint32_t kSoundMgr = 0x82EC4C18;
constexpr uint32_t kIdCategories[] = {2, 4, 5, 8, 9, 40, 41, 42};
// The table: T from sub_825FDDC0(*(sub_825E5E68() + 32), &T), as
// sub_825EA4E8 reads it.
uint32_t CallTable(PPCContext& ctx, uint8_t* base) {
  const auto saved = ctx;
  ctx.r1.u64 = saved.r1.u32 - 0x200;
  sub_825E5E68(ctx, base);
  uint32_t T = 0;
  if (const uint32_t obj = ctx.r3.u32 ? Rd32(base + ctx.r3.u32 + 32) : 0) {
    const uint32_t out = saved.r1.u32 - 0x100;
    Wr32(base + out, 0);
    ctx.r3.u64 = obj;
    ctx.r4.u64 = out;
    sub_825FDDC0(ctx, base);
    T = Rd32(base + out);
  }
  ctx = saved;
  return T;
}

// The names of mod id's own call at the table's row (his id's; a mod past 321: CallRow's).
void WriteCallNames(PPCContext& ctx, uint8_t* base, uint32_t id, uint32_t row) {
  const uint32_t T = CallTable(ctx, base);

  if (NameCallLog()) REXLOG_INFO("[svr2011] name call: table {:08X}", T);
  if (!T) return;
  for (uint32_t c : kIdCategories) {
    const uint32_t count = Rd32(base + T + 420 + c * 8), names = Rd32(base + T + 424 + c * 8);
    if (!names || row >= count) continue;
    char n[64];
    std::snprintf(n, sizeof n, "RA_JR_MOD_%u_%u", id, c);
    if (!std::strcmp(reinterpret_cast<const char*>(base + names + row * 64), n)) continue;  // (already)
    if (NameCallLog())
      REXLOG_INFO("[svr2011] name call: table {} [{}] was \"{:.60}\"", c, row,
                  reinterpret_cast<const char*>(base + names + row * 64));
    std::memset(base + names + row * 64, 0, 64);
    std::memcpy(base + names + row * 64, n, std::strlen(n));
  }
}
// announcer=<NAME>: every category where the base's entry says the base's own
// name ("RA_JR_SSN_MATTHARDY_1": the name from category 8) gets the same
// entry with NAME instead ("RA_JR_SSN_JEFFHARDY_1"), at the mod's id. The
// game picks the RA_TC_ announcer's from the RA_JR_ name itself.
void WriteAnnouncerNames(PPCContext& ctx, uint8_t* base, const Mod& m, uint32_t row) {
  const uint32_t T = CallTable(ctx, base);
  if (!T) return;
  auto entry = [&](uint32_t c, uint32_t id) -> char* {
    const uint32_t count = Rd32(base + T + 420 + c * 8), names = Rd32(base + T + 424 + c * 8);
    return names && id < count ? reinterpret_cast<char*>(base + names + id * 64) : nullptr;
  };
  const char* b8 = entry(8, m.base);  // "RA_JR_SSN_<BASE NAME>_<n>"
  if (!b8 || std::strncmp(b8, "RA_JR_SSN_", 10)) return;
  std::string token(b8 + 10, strnlen(b8 + 10, 50));
  if (const size_t u = token.rfind('_'); u != std::string::npos) token.resize(u);
  if (token.empty()) return;
  if (row != m.slot)  // (another mod's row: what an earlier match left there goes)
    for (uint32_t c = 1; c <= 45; ++c)
      if (char* d = entry(c, row)) std::memset(d, 0, 64), std::memcpy(d, "dummy", 5);
  for (uint32_t c = 1; c <= 45; ++c) {  // (the categories are 1..45: sub_825EA4E8)
    const char* b = entry(c, m.base);
    char* d = entry(c, row);
    if (!b || !d) continue;
    std::string n(b, strnlen(b, 63));
    const size_t at = n.find("_" + token + "_");
    if (at == std::string::npos) continue;
    n.replace(at + 1, token.size(), m.announcer);
    if (n.size() > 63 || !std::strcmp(d, n.c_str())) continue;
    if (NameCallLog()) REXLOG_INFO("[svr2011] name call: table {} [{}] \"{:.60}\" -> {}", c, row, d, n);
    std::memset(d, 0, 64);
    std::memcpy(d, n.data(), n.size());
  }
}
// hometown=: the announcer's introduction scripts (sound.pac, sub_825EA590)
// are a Superstar's (+0 >= 50: his whole recorded introduction, category 16)
// or a Created Superstar's (... city (category 10, index +12), state (11,
// +16; left out when the city's clip names it), the nickname's name calls
// (12 / 13 / 43 / 44 / 45, and 3 "accompanied by", index +20)). A mod with a
// hometown takes the second with the city and state set, and its nickname is
// a virtual index (kNameRow + the row of its name calls by character id)
// that sub_825EA4E8 below points at those rows (8 / 9 / 40 / 41 / 42 / 2).
constexpr uint32_t kNameRow = 0x4000;  // (below 0x8000: the index is sign-extended)
constexpr uint32_t kNoState = 59;      // (a state with no clip: THE CARIBBEAN)

// The entry of category c whose name is "RA_JR_<prefix>_<token>_..." (-1: none).
int FindCall(uint8_t* base, uint32_t T, uint32_t c, const char* prefix, const std::string& token) {
  const uint32_t count = Rd32(base + T + 420 + c * 8), names = Rd32(base + T + 424 + c * 8);
  if (!names) return -1;
  const std::string want = std::string("RA_JR_") + prefix + "_" + token + "_";
  for (uint32_t i = 0; i < count; ++i)
    if (!std::strncmp(reinterpret_cast<const char*>(base + names + i * 64), want.c_str(), want.size())) return int(i);
  return -1;
}

bool Hometown(PPCContext& ctx, uint8_t* base, uint32_t out, const Mod& m, uint32_t row) {
  const uint32_t T = CallTable(ctx, base);
  if (!T) return false;
  const int city = FindCall(base, T, 10, "HTC", m.hometown_city);
  const int state = m.hometown_state.empty() ? -1 : FindCall(base, T, 11, "HTS", m.hometown_state);
  if (city < 0 || (state < 0 && !m.hometown_state.empty())) {
    static bool told = false;
    if (!told) REXLOG_WARN("[svr2011] superstar mods: {}: no hometown clip {},{}", m.name, m.hometown_city, m.hometown_state);
    told = true;
    return false;
  }
  uint32_t nick;
  if (!m.announcer.empty()) {
    WriteAnnouncerNames(ctx, base, m, row);
    nick = kNameRow + row;
  } else if (!m.voice.empty()) {
    WriteCallNames(ctx, base, m.slot, row);
    nick = kNameRow + row;
  } else if (m.call >= 0) {
    nick = uint32_t(m.call);  // (a Created Superstar nickname's own calls)
  } else {
    nick = kNameRow + m.base;
  }
  Wr32(base + out, 0);  // (the Created Superstar script)
  Wr32(base + out + 12, uint32_t(city));
  Wr32(base + out + 16, state < 0 ? kNoState : uint32_t(state));
  base[out + 20] = uint8_t(nick >> 8), base[out + 21] = uint8_t(nick);
  if (NameCallLog()) REXLOG_INFO("[svr2011] name call: {} from city {} state {}, names row {:X}", m.name, city, state, nick);
  return true;
}

// sub_825EA4E8(_, &name, category, index): the announcer's event name. A
// virtual nickname (Hometown) in a nickname category: the name call of that
// row in the same kind of category by character id.
REX_EXTERN(__imp__sub_825EA4E8);
REX_HOOK_RAW(sub_825EA4E8) {
  const uint32_t name = ctx.r4.u32, c = ctx.r5.u32, i = ctx.r6.u32 & 0xFFFF;
  __imp__sub_825EA4E8(ctx, base);
  if (!name || i < kNameRow || i >= kNameRow + 0x1000) return;
  uint32_t to = 0;
  switch (c) {
    case 12: to = 8; break;
    case 13: to = 9; break;
    case 43: to = 40; break;
    case 44: to = 41; break;
    case 45: to = 42; break;
    case 3: to = 2; break;
    default: return;
  }
  const uint32_t T = CallTable(ctx, base);
  if (!T) return;
  const uint32_t row = i - kNameRow, count = Rd32(base + T + 420 + to * 8), names = Rd32(base + T + 424 + to * 8);
  if (names && row < count) Wr32(base + name, names + row * 64);
}

// A Created Superstar with a stock Superstar's name calls: <game>/Mods/
// caw_announcer.txt, lines "<his full name>=<NAME>" (a name call's clip,
// port/tools/announcer_calls.json's superstars, or one the banks still have:
// JEFFHARDY). The announcer then takes the Superstar introduction - NAME's
// own recorded one (his hometown, his name). A NAME with no row of its own
// gets the CAW's row (by its id, 0..49: "dummy", unused) written from Matt
// Hardy's with the name swapped (WriteAnnouncerNames).
constexpr uint32_t kTemplateCall = 112;  // (Matt Hardy: every category his name is in)
std::map<std::string, std::string> CawCalls() {
  if (svr2011::NoMods()) return {};  // (Start Without Mods: no_mods.h)
  static std::map<std::string, std::string> calls;
  static fs::file_time_type stamp{};
  const fs::path file = g_game / "Mods" / "caw_announcer.txt";
  std::error_code ec;
  const auto t = fs::last_write_time(file, ec);
  if (ec) {
    calls.clear();
    return calls;
  }
  if (t == stamp) return calls;
  stamp = t;
  calls.clear();
  if (FILE* f = std::fopen(file.string().c_str(), "rb")) {
    char line[256];
    while (std::fgets(line, sizeof line, f)) {
      std::string l = line;
      while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
      const size_t eq = l.rfind('=');
      if (eq == std::string::npos || eq == 0) continue;
      std::string name;
      for (char c : l.substr(eq + 1))
        if (std::isalnum(uint8_t(c)) && name.size() < 24) name.push_back(char(std::toupper(uint8_t(c))));
      if (!name.empty()) calls[l.substr(0, eq)] = name;
    }
    std::fclose(f);
  }
  REXLOG_INFO("[svr2011] superstar mods: {} Created Superstars with stock name calls", calls.size());
  return calls;
}

// The Created Superstar in slot `slot`: his full name (roster record +34,
// 8-bit, as the roster's names are) and id (+32).
bool CawName(PPCContext& ctx, uint8_t* base, uint32_t slot, std::string* name, uint32_t* id) {
  const uint32_t roster = Rd32(base + 0x82EDEA88);
  if (!roster) return false;
  const auto saved = ctx;
  ctx.r3.u64 = roster;
  ctx.r4.u64 = slot;
  sub_828B5A18(ctx, base);
  const uint32_t rec = ctx.r3.u32;
  ctx = saved;
  if (!rec) return false;
  *id = uint32_t(base[rec + 32]) << 8 | base[rec + 33];
  name->clear();
  for (uint32_t k = 0; k < 40 && base[rec + 34 + k]; ++k) name->push_back(char(base[rec + 34 + k]));
  return !name->empty();
}

void CawCall(PPCContext& ctx, uint8_t* base, uint32_t out, uint32_t slot) {
  const auto calls = CawCalls();
  if (calls.empty() && !NameCallLog()) return;
  std::string name;
  uint32_t id = 0;
  if (!CawName(ctx, base, slot, &name, &id) || id >= 50) return;
  if (NameCallLog()) REXLOG_INFO("[svr2011] name call: Created Superstar \"{}\" (id {})", name, id);
  const auto c = calls.find(name);
  if (c == calls.end()) return;
  const uint32_t T = CallTable(ctx, base);
  if (!T) return;
  if (const int s = FindCall(base, T, 8, "SSN", c->second); s >= 50) {
    Wr32(base + out, uint32_t(s));
    Wr32(base + out + 4, uint32_t(s));
  } else {
    Mod t;
    t.base = kTemplateCall, t.slot = id, t.announcer = c->second;
    WriteAnnouncerNames(ctx, base, t, id);
    Wr32(base + out, kTemplateCall);  // (the Superstar script; his rows at the CAW's id)
    Wr32(base + out + 4, id);
  }
  if (NameCallLog()) REXLOG_INFO("[svr2011] name call: Created Superstar {} (id {}) as {}", name, id, c->second);
}

// A stock or DLC Superstar the announcer's table has no name for: DLC John Cena (purple, id 57) and DLC Undertaker
// (biker, id 58) are "dummy" in every by-id category, the DLC's own sound_dlc_02.pac copy too (report
// 20261101-023939-02ef48: no ring-announcer name, generic commentary), and their commentary ids 10007 / 10008 make
// no bank. They borrow the calls of the same person - the record's +228 (same person) when that one has a name,
// else the roster record with the same name that has one (JOHN CENA 139, UNDERTAKER 103). 0: none (a name of its
// own, a mod, or no donor). Category 8 is the name ("RA_JR_SSN_<NAME>_1").
bool HasCallName(uint8_t* base, uint32_t T, uint32_t id) {
  const uint32_t count = Rd32(base + T + 420 + 8 * 8), names = Rd32(base + T + 424 + 8 * 8);
  return names && id < count && std::strcmp(reinterpret_cast<const char*>(base + names + id * 64), "dummy") != 0;
}
const uint8_t* RosterRecord(uint8_t* base, uint32_t id) {
  if (!id || id >= 1000) return nullptr;
  const uint32_t si = svr2011::RosterIndex(base, id);
  if (si >= 512) return nullptr;
  const uint8_t* r = base + svr2011::RosterEntry(kRecords, kRecordSize, si);
  return Rd16(r + kOwnId) == id ? r : nullptr;
}
uint32_t CallDonor(PPCContext& ctx, uint8_t* base, uint32_t id) {
  static std::mutex mu;
  static std::map<uint32_t, uint32_t> found;  // (per id, once the table is up)
  if (id < 50 || id >= 1000 || ModOf(id)) return 0;
  {
    std::lock_guard lock(mu);
    if (const auto f = found.find(id); f != found.end()) return f->second;
  }
  const uint32_t T = CallTable(ctx, base);
  const uint8_t* rec = RosterRecord(base, id);
  if (!T || !rec) return 0;
  uint32_t donor = 0;
  if (!HasCallName(base, T, id)) {
    const uint32_t same = Rd16(rec + kSamePerson);
    if (same != id && RosterRecord(base, same) && !ModOf(same) && HasCallName(base, T, same)) donor = same;
    const std::string name(reinterpret_cast<const char*>(rec + kFullName), strnlen(reinterpret_cast<const char*>(rec + kFullName), 32));
    for (uint32_t other = 50; !donor && !name.empty() && other < 1000; ++other) {
      const uint8_t* o = other != id && !ModOf(other) ? RosterRecord(base, other) : nullptr;
      if (o && !std::strncmp(reinterpret_cast<const char*>(o + kFullName), name.c_str(), 32) && HasCallName(base, T, other))
        donor = other;
    }
    REXLOG_INFO("[svr2011] name call: {} (id {}, same person {}) has no name call - {}", name, id, same,
                donor ? fmt::format("uses id {}'s", donor) : std::string("none to borrow"));
  }
  std::lock_guard lock(mu);
  found[id] = donor;
  return donor;
}

namespace {
uint32_t CallR3(PPCContext& ctx, uint8_t* base, void (*fn)(PPCContext&, uint8_t*), uint32_t r3, uint32_t r4);
}  // namespace
// Big roster's mods (ids from 322) had no name call (report 4f149c): sub_825EA208 takes an id past 321 for no one it
// knows and gives superstar 102 with call 0 instead - and 102's title. HighModCall puts the person back: his id, and
// the title of his own (+8, as the game asks for it: sub_828BDEF8, when the match isn't of the kind that skips it).
constexpr uint32_t kMatchSlots = 0x82EDEA88;  // (-> the match's people: sub_828B5A58(it, slot) = the id)
const Mod* HighModCall(PPCContext& ctx, uint8_t* base, uint32_t out, uint32_t slot) {
  if (slot == 0xFFFFFFFFu || Rd32(base + out) != 102 || !svr2011::BigRosterOn()) return nullptr;
  const uint32_t slots = Rd32(base + kMatchSlots);
  const uint32_t id = slots ? CallR3(ctx, base, sub_828B5A58, slots, slot) : 0;
  const Mod* m = id >= 322 && id < svr2011::kMaxIds ? ModOf(id) : nullptr;
  if (!m) return nullptr;
  Wr32(base + out, id);
  Wr32(base + out + 4, id);
  const uint32_t kind = CallR3(ctx, base, sub_82573F18, 0, 0);
  if (kind && !Rd32(base + kind + 4)) {
    const uint32_t rules = CallR3(ctx, base, sub_825740C8, 0, 0);
    uint32_t title = 255;
    if (rules && base[rules + 14]) title = CallR3(ctx, base, sub_828BDEF8, id, 1);
    if (title == 255) title = CallR3(ctx, base, sub_828BDEF8, id, 2);
    Wr32(base + out + 8, title);
  }
  return m;
}
// The row of the announcer's name table a mod's own call goes in: his id's - the by-id categories have 322 rows, some
// 352 or 426, so a mod past 321 takes the row of a mod who isn't in the match (big roster's ids are only given out
// once the low ones are taken), one whose row is never read (no recording and no announcer= of his own) if there is
// one. The rows are written at each announcement, and each person of the match (slots 0-8) gets another one.
// 0: none (his base's call then).
uint32_t CallRow(PPCContext& ctx, uint8_t* base, const Mod& m, uint32_t slot) {
  if (m.slot < 322) return m.slot;
  const uint32_t slots = Rd32(base + kMatchSlots);
  if (!slots) return 0;
  uint32_t people[9];
  for (uint32_t i = 0; i < 9; ++i) people[i] = CallR3(ctx, base, sub_828B5A58, slots, i);
  std::vector<uint32_t> rows;
  for (int own = 0; own < 2; ++own)  // (0: rows never read; 1: a recording's, written again before it is read)
    for (uint32_t id = 100; id < 322; ++id) {
      const Mod* o = ModOf(id);
      if (!o || !o->announcer.empty() || o->voice.empty() != (own == 0)) continue;
      if (std::find(std::begin(people), std::end(people), id) == std::end(people)) rows.push_back(id);
    }
  return slot < rows.size() ? rows[slot] : 0;
}

REX_EXTERN(__imp__sub_825EA208);
REX_HOOK_RAW(sub_825EA208) {
  const uint32_t out = ctx.r3.u32, slot = ctx.r4.u32;
  __imp__sub_825EA208(ctx, base);
  if (!out) return;
  if (const Mod* high = HighModCall(ctx, base, out, slot)) {
    static std::atomic<int> told{0};
    if (told.fetch_add(1) < 8)
      REXLOG_INFO("[svr2011] superstar mods: the announcer's {} (id {}, past 321): his own name call", high->name, high->slot);
  }
  if (Rd32(base + out) < 50) {
    CawCall(ctx, base, out, slot);
    return;
  }
  if (NameCallLog())
    REXLOG_INFO("[svr2011] name call: announcer id {} call {} nickname {}", Rd32(base + out), Rd32(base + out + 4),
                Rd16(base + out + 20));
  const Mod* m = ModOf(Rd32(base + out));
  if (!m) {
    if (const uint32_t donor = CallDonor(ctx, base, Rd32(base + out)))
      Wr32(base + out + 4, donor);  // (his own id stays: the call index is the donor's, as a mod's base)
    return;
  }
  const bool own = !m->announcer.empty() || !m->voice.empty();
  const uint32_t row = own ? CallRow(ctx, base, *m, slot) : m->slot;
  if (row) {
    if (!m->hometown_city.empty() && Hometown(ctx, base, out, *m, row)) return;
    if (own) Wr32(base + out + 4, row);
    if (!m->announcer.empty()) {  // (the game's own clips of that name)
      WriteAnnouncerNames(ctx, base, *m, row);
      return;
    }
    if (!m->voice.empty()) {  // (its own recording: the mod's own, silent, event names; PlayVoice)
      WriteCallNames(ctx, base, m->slot, row);
      return;
    }
  }
  if (m->call < 0) {
    Wr32(base + out + 4, m->base);
  } else {
    Wr32(base + out, 0);  // (a Created Superstar's: the nickname is used)
    base[out + 20] = uint8_t(m->call >> 8), base[out + 21] = uint8_t(m->call);
  }
}
// Commentary: the bank "Comm_<name>" for n = the id (ids 50-69: n + 9950;
// CAWs: nickname + 1, the CAS_* names) - sub_8261EAB0(buf, n) makes the
// name, sub_825FDCD8(n) leaves out ids without commentary (0).
const Mod* ModOfCommentary(uint32_t n) { return ModOf(n >= 10000 && n < 10070 ? n - 9950 : n); }
REX_EXTERN(__imp__sub_8261EAB0);
REX_HOOK_RAW(sub_8261EAB0) {
  const uint32_t n = ctx.r4.u32, buf = ctx.r3.u32;
  if (const Mod* m = ModOfCommentary(ctx.r4.u32)) {
    ctx.r4.u64 = m->call < 0 ? m->base : uint32_t(m->call + 1);
  } else if (const uint32_t id = n >= 10000 && n < 10070 ? n - 9950 : n; id >= 50) {
    if (const uint32_t donor = CallDonor(ctx, base, id))  // (DLC Cena / Undertaker: the same person's commentary)
      ctx.r4.u64 = donor < 70 ? donor + 9950 : donor;
  }
  const uint32_t used = ctx.r4.u32;
  __imp__sub_8261EAB0(ctx, base);
  if (NameCallLog() && buf)
    REXLOG_INFO("[svr2011] name call: commentary {} -> {} \"{:.40}\"", n, used, reinterpret_cast<const char*>(base + buf));
}
// ---- The wrestlers' commentary banks before the bell (reports a18f92 / 0f2a63)
// sub_825FF060(loader, ...) - run by its callers at the picks, the entrances and in the match - keeps a commentary bank (Comm_<id>.bnk, the name from sub_8261EAB0)
// loaded per person: 9 entries at loader +268, 12 bytes each (+0 the id loaded, 0 none; +4 the person's sound
// object, +4 its state: 2 busy). For a person whose superstar (sub_8257C280(*0x82EC1A68, i) -> +0 -> sub_828B7028,
// ids 50-69 + 9950; a Created Superstar's - sub_828B6CB0 - its nickname sub_828B5B48(roster, i) + 1) has commentary
// (sub_825FDCD8) and isn't loaded, it loads it - one at a time, and only while two busy
// checks (sub_8262AB00(0), sub_825F4238()) are clear. The entrances give it time: each wrestler's comes as his
// entrance starts. With ENTRANCES off the match's sequencer (vtable 82008E28) leaves the entrances' stage (vtable
// 8200A190) after 0.7 s; a bank still missing then came seconds into the match - or, on a slower PC, never (the
// commentators didn't say the names; it stays loaded after, so a later match was fine).
// Here that stage of the match's sequencer (sub_82320DD0 with its vtable; the menus' sequencer has a stage of that
// vtable too) isn't done (its done check sub_8286E4C8: +8) while a wrestler's bank is missing, at most
// kBankWaitMs. What gets the next bank going is sub_825FF618(obj, arg): it readies the 9 people's sound slots
// (sub_825FE8F0 each - a slot's state +4 to 1) and runs the loader; the game calls it at the picks and as each
// entrance starts, so with ENTRANCES off only once. While it waits it is called as the game calls it (its last
// arguments) at once and again every 2 s: the same checks, one load at a time. Logged once per match. Not online
// (P2POnlineMode): a lockstep match's two games must leave the stage on the same frame - left as the game has it.
namespace {
constexpr uint32_t kMatchSequencerVt = 0x82008E28, kEntrancesStageVt = 0x8200A190;
constexpr int64_t kBankWaitMs = 6000;
std::mutex g_bank_mutex;
std::vector<uint32_t> g_banks_missing;  // (the loader's last frame: ids wanted, not loaded)
int64_t g_banks_seen_at = 0;            // (ms: that frame)
std::string g_banks_table;              // (test aid SVR2011_TEST_BANK_LOG=1: the loader's entries, that frame)
bool BankLog() {
  static const bool on = std::getenv("SVR2011_TEST_BANK_LOG") != nullptr;
  return on;
}
int64_t g_bank_wait_from = 0, g_bank_last_ask = 0;
bool g_bank_told = false;
int64_t g_bank_told_at = 0;  // (ms: when the bell's hold last finished - a later match's fallback isn't held by it)
std::vector<uint32_t> g_bank_waited_for;
thread_local bool t_match_sequencer = false;  // (inside the match's sequencer: sub_82320DD0)
uint32_t g_ready_args[2] = {};  // (sub_825FF618's last run: r3 r4)
int64_t g_ready_args_at = 0, g_ready_called_at = 0;
int g_ready_calls = 0;
// (the fallback: the match it is for - MatchPlacements() as last seen, and since when (ms) - readyings this match, the
// last one, its ids. Report 80167f: keyed to the match clock (0x82E3CD0C) it ran at the character select - that clock
// counts there too - and was used up before the match)
uint32_t g_fb_placements = 0;
int64_t g_fb_from = 0;
int g_fb_calls = 0;
int64_t g_fb_last = 0;
bool g_fb_logged = false;
std::vector<uint32_t> g_fb_ids;
uint32_t g_last_loader = 0;  // (the commentary loader last seen: sub_825FF060's r3)
std::vector<std::pair<uint32_t, uint32_t>> g_fb_missing;  // (its last frame: slot, id wanted and not loaded)
uint32_t g_fb_wrestlers = 0;  // (the match placed last: its wrestlers' persons 0-5, a bit each)
// (report 278f37, log only: a player's 2.2.5 / 2.2.6 logs had no "commentary banks:" line in any match - the hold
// below never passed its checks there. While a wrestler's bank stays missing 10 s, one line says what the bell's check
// saw: its calls, how many inside the match's sequencer, the stages' vtables there, the sequencers' vtables)
int64_t g_gate_missing_from = 0;
bool g_gate_logged = false;
uint32_t g_gate_calls = 0, g_gate_in_seq = 0, g_gate_done_in_seq = 0;
std::vector<uint32_t> g_gate_stage_vts, g_gate_seq_vts;
void GateNote(std::vector<uint32_t>& v, uint32_t vt) {
  if (v.size() < 8 && std::find(v.begin(), v.end(), vt) == v.end()) v.push_back(vt);
}

uint32_t CallR3(PPCContext& ctx, uint8_t* base, void (*fn)(PPCContext&, uint8_t*), uint32_t r3, uint32_t r4 = 0) {
  PPCContext c = ctx;
  c.r3.u64 = r3, c.r4.u64 = r4;
  fn(c, base);
  return c.r3.u32;
}
}  // namespace

REX_EXTERN(__imp__sub_825FF060);
REX_HOOK_RAW(sub_825FF060) {
  const uint32_t loader = ctx.r3.u32;
  const PPCContext entry = ctx;
  __imp__sub_825FF060(ctx, base);
  const uint32_t people = Rd32(base + 0x82EC1A68);
  if (!loader || !people || !Rd32(base + 0x82EDEA88)) return;
  std::vector<uint32_t> missing;                         // (the hold's and the gate's: slots with a sound object)
  std::vector<std::pair<uint32_t, uint32_t>> fb_missing;  // (the fallback's: slot, id - with an object or not)
  std::string table;
  PPCContext c = entry;
  for (uint32_t i = 0; i < 9; ++i) {
    const uint32_t e = loader + 268 + i * 12;
    table += fmt::format(" {}:{}/{:08X}/{}", i, Rd32(base + e), Rd32(base + e + 4),
                         Rd32(base + e + 4) ? Rd16(base + Rd32(base + e + 4) + 4) : 0);
    const uint32_t p = CallR3(c, base, sub_8257C280, people, i);
    if (!p) continue;
    uint32_t id = CallR3(c, base, sub_828B7028, Rd32(base + p));
    if (id >= 50 && id < 70) id += 9950;
    if (CallR3(c, base, sub_828B6CB0, id)) id = uint32_t(int16_t(CallR3(c, base, sub_828B5B48, Rd32(base + 0x82EDEA88), i)) + 1);
    if (!id || id == 512 || !CallR3(c, base, sub_825FDCD8, id)) continue;  // (512: an empty person - no one)
    table += fmt::format("={}", id);  // (this slot's person, with commentary)
    if (Rd32(base + e) == id) continue;
    // (report 80167f: for the fallback a person whose sound slot has no object yet counts too - the loader skips
    // him until his slot is readied; CommBanksFrame keeps only the match's own people - the list holds others)
    fb_missing.emplace_back(i, id);
    if (Rd32(base + e + 4)) missing.push_back(id);
  }
  std::unique_lock<std::mutex> lock(g_bank_mutex);
  const int64_t seen = NowMs();
  g_last_loader = loader;
  g_fb_missing = std::move(fb_missing);
  if (missing.empty()) {
    g_gate_missing_from = 0, g_gate_logged = false;
  } else if (!g_gate_missing_from) {
    g_gate_missing_from = seen, g_gate_calls = g_gate_in_seq = g_gate_done_in_seq = 0;
    g_gate_stage_vts.clear(), g_gate_seq_vts.clear();
  } else if (!g_gate_logged && seen - g_gate_missing_from > 10000) {
    g_gate_logged = true;
    std::string ids, st, sq;
    for (uint32_t id : missing) ids += fmt::format(" {}", id);
    for (uint32_t v : g_gate_stage_vts) st += fmt::format(" {:08X}", v);
    for (uint32_t v : g_gate_seq_vts) sq += fmt::format(" {:08X}", v);
    REXLOG_INFO("[svr2011] commentary banks: still missing{} after 10 s - the bell's check ran {}x, {}x in the match's "
                "sequencer ({}x done), stages there:{}; sequencers:{}; told {}, online {}", ids, g_gate_calls,
                g_gate_in_seq, g_gate_done_in_seq, st.empty() ? " -" : st, sq.empty() ? " -" : sq, g_bank_told,
                svr2011::P2POnlineMode());
  }
  g_banks_missing = std::move(missing);
  g_banks_seen_at = seen;
  g_banks_table = std::move(table);
}

// The fallback (report 278f37, 2.2.7; redone for report 80167f, 2.2.8). The hold at the bell (below) only runs where
// the match's sequencer and its entrance stage are the ones it knows - players' logs (278f37, 80167f) have no
// "commentary banks:" line from it in any match with ENTRANCES off, and their wrestlers' banks never came. So, offline,
// in the first 10 s of the match placed last (MatchPlacements: its people placed - after the entrances' stage, on or
// off), with the hold not finished for this match and a bank still missing: the slots readied and the loader run as
// the game does as an entrance starts (sub_825FF618, its last arguments - the commentary object, checked to own the
// loader), every 2 s, 5 times at most; one line per match. Not while an entrance runs (its state object, 0x82EDE664)
// and not in a Royal Rumble (rules 0x14-0x18: its later entrants come in, and load, during the match).
// 2.2.7 ran it from the loader itself: the loader isn't called in a match - it ran at the character select instead
// (the match clock it used counts there too) and was spent there. Now from the world update (frame_rate.cpp), at the
// top of a frame. Test aids: SVR2011_TEST_BANK_FALLBACK_ONLY=1 - the hold does nothing (as on the players' PCs);
// SVR2011_TEST_BANK_FALLBACK_OFF=1 - no fallback (as 2.2.6).
namespace svr2011 {
void CommBanksFrame(PPCContext& ctx, uint8_t* base) {
  static const bool fb_off = std::getenv("SVR2011_TEST_BANK_FALLBACK_OFF") != nullptr;
  if (fb_off) return;
  uint32_t args[2] = {};
  {
    std::lock_guard<std::mutex> lock(g_bank_mutex);
    const uint32_t placed = MatchPlacements();
    if (!placed) return;
    const int64_t now = NowMs();
    if (placed != g_fb_placements) {  // (a new match - placed three times as it loads: within 5 s, the same one)
      if (now - g_fb_from > 5000) g_fb_from = now, g_fb_calls = 0, g_fb_logged = false, g_fb_ids.clear();
      g_fb_placements = placed;
    }
    if (g_fb_logged) return;
    const bool in_match = now - g_fb_from < 10000;
    std::vector<uint32_t> missing;  // (the match's own wrestlers, as placed: g_fb_wrestlers)
    for (const auto& [slot, id] : g_fb_missing)
      if (slot < 6 && (g_fb_wrestlers >> slot & 1)) missing.push_back(id);
    if (g_fb_calls && (missing.empty() || !in_match)) {  // (the line: done or out of time)
      g_fb_logged = true;
      std::string ids, left;
      for (uint32_t id : g_fb_ids) ids += fmt::format(" {}", id);
      for (uint32_t id : missing) left += fmt::format(" {}", id);
      REXLOG_INFO("[svr2011] commentary banks: fallback - readied {}x in the match's first seconds for{}; {} - slots{}",
                  g_fb_calls, ids, missing.empty() ? std::string("all loaded") : "still missing:" + left, g_banks_table);
      return;
    }
    uint32_t rule = 0, arena = 0;
    LastMatch(&rule, &arena);
    const bool told_here = g_bank_told && g_fb_from - g_bank_told_at < 30000;
    if (!in_match || missing.empty() || told_here || g_fb_calls >= 5 || now - g_fb_last < 2000 ||
        Rd32(base + 0x82EDE664) || (rule >= 0x14 && rule <= 0x18) || !g_ready_args[0] || !g_last_loader ||
        Rd32(base + g_ready_args[0] + 20) != g_last_loader || P2POnlineMode())
      return;
    args[0] = g_ready_args[0], args[1] = g_ready_args[1], g_fb_last = now, ++g_fb_calls;
    for (uint32_t id : missing)
      if (std::find(g_fb_ids.begin(), g_fb_ids.end(), id) == g_fb_ids.end()) g_fb_ids.push_back(id);
  }
  PPCContext f = ctx;
  f.r3.u64 = args[0], f.r4.u64 = args[1];
  sub_825FF618(f, base);
}
}  // namespace svr2011

REX_EXTERN(__imp__sub_825FF618);
REX_HOOK_RAW(sub_825FF618) {
  {
    std::lock_guard<std::mutex> lock(g_bank_mutex);
    g_ready_args[0] = ctx.r3.u32, g_ready_args[1] = ctx.r4.u32;
    g_ready_args_at = NowMs();
  }
  __imp__sub_825FF618(ctx, base);
}

REX_EXTERN(__imp__sub_82320DD0);
REX_HOOK_RAW(sub_82320DD0) {
  const uint32_t flow = ctx.r3.u32;
  const bool was = t_match_sequencer;
  t_match_sequencer = ctx.r3.u32 && Rd32(base + ctx.r3.u32) == kMatchSequencerVt;
  if (ctx.r3.u32) {
    std::lock_guard<std::mutex> lock(g_bank_mutex);
    GateNote(g_gate_seq_vts, Rd32(base + ctx.r3.u32));
  }
  __imp__sub_82320DD0(ctx, base);
  t_match_sequencer = was;
  svr2011::hctp::AnywhereFlow(ctx, base, flow);  // (a room of the Slobber Knocker ANYWHERE that is over: hctp/slobber_anywhere.cpp)
}

REX_EXTERN(__imp__sub_8286E4C8);
REX_HOOK_RAW(sub_8286E4C8) {
  const uint32_t stage = ctx.r3.u32;
  __imp__sub_8286E4C8(ctx, base);
  {
    std::lock_guard<std::mutex> lock(g_bank_mutex);
    ++g_gate_calls;
    if (t_match_sequencer) {
      ++g_gate_in_seq;
      if (ctx.r3.u32) ++g_gate_done_in_seq;
      if (stage) GateNote(g_gate_stage_vts, Rd32(base + stage));
    }
  }
  static const bool fallback_only = std::getenv("SVR2011_TEST_BANK_FALLBACK_ONLY") != nullptr;
  if (fallback_only || !t_match_sequencer || !ctx.r3.u32 || !stage || Rd32(base + stage) != kEntrancesStageVt) return;
  int64_t now = NowMs();
  uint32_t args[2] = {};
  {
    std::lock_guard<std::mutex> lock(g_bank_mutex);
    if (now - g_bank_last_ask > 2000)  // (a new match)
      g_bank_wait_from = now, g_bank_told = false, g_bank_waited_for.clear(), g_ready_called_at = 0, g_ready_calls = 0;
    g_bank_last_ask = now;
    if (g_bank_told) return;
    if (svr2011::P2POnlineMode()) {  // (lockstep: no hold, no extra readying)
      g_bank_told = true;
      REXLOG_INFO("[svr2011] commentary banks: online - the bell's load left as the game has it");
      return;
    }
    const bool missing = now - g_banks_seen_at < 30000 && !g_banks_missing.empty();
    if (missing && g_ready_args[0] && now - g_ready_args_at < 30000 && now - g_ready_called_at >= 2000) {
      args[0] = g_ready_args[0], args[1] = g_ready_args[1], g_ready_called_at = now, ++g_ready_calls;
      for (uint32_t id : g_banks_missing)
        if (std::find(g_bank_waited_for.begin(), g_bank_waited_for.end(), id) == g_bank_waited_for.end())
          g_bank_waited_for.push_back(id);
    }
  }
  if (args[0]) {  // (waiting: the slots readied and the loader run, as the game does as an entrance starts)
    PPCContext c = ctx;
    c.r3.u64 = args[0], c.r4.u64 = args[1];
    sub_825FF618(c, base);
    now = NowMs();
  }
  std::lock_guard<std::mutex> lock(g_bank_mutex);
  const bool fresh = now - g_banks_seen_at < 30000;  // (the loader ran lately: else nothing to wait for)
  const int64_t waited = now - g_bank_wait_from;
  if (fresh && !g_banks_missing.empty() && waited < kBankWaitMs) {
    for (uint32_t id : g_banks_missing)
      if (std::find(g_bank_waited_for.begin(), g_bank_waited_for.end(), id) == g_bank_waited_for.end())
        g_bank_waited_for.push_back(id);
    ctx.r3.u64 = 0;  // (not done: the entrances' stage stays)
    return;
  }
  g_bank_told = true, g_bank_told_at = now;
  if (BankLog())
    REXLOG_INFO("[svr2011] commentary banks: test - loader seen {} ms ago, {} missing; entries{}", now - g_banks_seen_at,
                g_banks_missing.size(), g_banks_table);
  std::string ids, left;
  for (uint32_t id : g_bank_waited_for) ids += fmt::format(" {}", id);
  if (fresh)
    for (uint32_t id : g_banks_missing) left += fmt::format(" {}", id);
  if (g_bank_waited_for.empty())
    REXLOG_INFO("[svr2011] commentary banks: the wrestlers' are loaded or loading at the bell's load (no wait)");
  else
    REXLOG_INFO("[svr2011] commentary banks: waited {:.2f} s for{} (slots readied {}x){}", waited / 1000.0, ids,
                g_ready_calls, left.empty() ? " - all asked for" : " - gave up, still missing:" + left);
}

// Report 80167f: one line per match as its people are placed (after the entrances' stage, before the bell), whatever
// the hold and the fallback did - the commentary loader's 9 slots as its last frame left them (i:loaded id/sound
// object/state, "=id": that person's wrestler, with commentary), who is missing, and whether the bell's hold ran.
// (A match is placed three times as it loads: once.)
namespace svr2011 {
void CommBanksMatchPlaced(uint8_t* base) {
  std::lock_guard<std::mutex> lock(g_bank_mutex);
  // (the match's wrestlers as placed - its characters by person, 0x82E3CC50, persons 0-5: the fallback's only ones.
  // Later the list gains others - a person 3 after the bell in a one on one - whose banks the game doesn't load)
  uint32_t wrestlers = 0;
  for (uint32_t i = 0; i < 6; ++i)
    if (Rd32(base + 0x82E3CC50 + i * 4)) wrestlers |= 1u << i;
  const int64_t now = NowMs();
  static int64_t last = 0;
  if (now - last < 5000) {
    g_fb_wrestlers |= wrestlers;  // (placed again as it loads: the same match)
    return;
  }
  last = now;
  g_fb_wrestlers = wrestlers;
  std::string left;
  for (const auto& [slot, id] : g_fb_missing)
    if (slot < 6 && (wrestlers >> slot & 1)) left += fmt::format(" {}", id);
  const bool told_here = g_bank_told && now - g_bank_told_at < 30000;
  REXLOG_INFO("[svr2011] commentary banks: match placed - loader {}; slots{}; missing{}; the bell's hold {}",
              g_banks_seen_at ? fmt::format("seen {} ms ago", now - g_banks_seen_at) : std::string("never seen"),
              g_banks_table.empty() ? " -" : g_banks_table, left.empty() ? " none" : left,
              told_here ? "ran" : "didn't run");
}
}  // namespace svr2011

// ---- An entrance per attire (manifest attire<N>_entrance=<number>)
//
// The match takes a wrestler's entrance number from the entrance manager's
// copy of his profile block (S = mgr + 36 + idx * 280, idx = his match slot):
// sub_82756538(mgr, idx, part) the normal one (part 0: S+16 unless he has a
// created entrance, S+195 != 0), sub_82756718 / sub_82756768(mgr, idx) the
// champion and multi-title ones; sub_8275E480 then picks among them by the
// titles he holds. The stock game varies it by attire only in code (Rey
// Mysterio's "Evil" attire -> 512 in sub_8275E480). Here a mod's attire with
// its own entrance gets it from all three, so it is used with or without a
// title; a team entrance (sub_82756260) and a created entrance are left alone.
// The attire is the match slot's costume key (slot record
// *(0x82E3DDFC) + 132 + idx * 52, +16: id * 100 + attire * 10 + kind; mod
// attire N = attire digit N - 1). Research: docs/ENTRANCE_ATTIRES.md.
namespace {
constexpr uint32_t kSlotTable = 0x82E3DDFC, kSlotsAt = 132, kSlotSize = 52, kSlotKey = 16;
// The slots of entrance manager g_attire_player_mgr given a player's own entrance for their attire (AttireEntrances,
// below): the player's choice wins over a manifest's attire<N>_entrance= - its number getters leave these alone.
uint32_t g_attire_player_mgr = 0, g_attire_player_mask = 0;
int EntranceForAttire(PPCContext& ctx, uint8_t* base, uint32_t mgr, uint32_t idx, bool part0) {
  if (idx >= 16) return -1;
  if (mgr == g_attire_player_mgr && (g_attire_player_mask >> idx & 1)) return -1;
  const uint32_t table = Rd32(base + kSlotTable);
  if (!table) return -1;
  const uint32_t key = Rd32(base + table + kSlotsAt + idx * kSlotSize + kSlotKey);
  const Mod* m = ModOf(key / 100);
  const uint32_t attire = key / 10 % 10;
  int own = -1;  // (an attire mod's entrance=)
  if (!m) {
    if (const AttireMod* am = AttireModOf(key / 100, attire); am && am->entrance > 0) own = am->entrance;
    else if (const auto it = g_attire_entrance_only.find({key / 100, attire}); it != g_attire_entrance_only.end()) own = it->second;
  }
  if (own <= 0 && (!m || attire >= 4 || m->attire_entrance[attire] <= 0)) return -1;
  if (part0 && base[mgr + 36 + idx * 280 + 195]) return -1;  // (a created entrance)
  const auto saved = ctx;
  ctx.r3.u64 = mgr;
  ctx.r4.u64 = idx;
  sub_82756260(ctx, base);  // (a team's entrance)
  const bool team = ctx.r3.u32 != 0;
  ctx = saved;
  if (team) return -1;
  static int logged = 0;
  const int n = own > 0 ? own : m->attire_entrance[attire];
  if (logged++ < 16)
    REXLOG_INFO("[svr2011] superstar mods: {} attire {}: entrance {}", m ? m->name : std::to_string(key / 100), attire + 1, n);
  return n;
}

// A mod whose profile keeps entrance 0 (a save's entrance block all zero - kept as the mod's own profile, the save's
// late write after SetEntranceMedia): CREATE AN ENTRANCE made its entrance stage, part 0 played 0 and the stage ended
// at once - the editor backed out to its menu (Android reports a81bee / 9d32ce: Kane '06, Shawn Michaels, Owen Hart;
// reproduced on PC with a zeroed block). Entrance 0 for a mod's slot (not a created entrance's): its own entrance= when
// that has a script, else its base's default.
uint32_t ModZeroEntrance(uint8_t* base, uint32_t mgr, uint32_t idx, uint32_t n) {
  if (n || idx >= 16 || base[mgr + 36 + idx * 280 + 195]) return n;  // (a created entrance: its parts are its own)
  const uint32_t table = Rd32(base + kSlotTable);
  if (!table) return n;
  const uint32_t key = Rd32(base + table + kSlotsAt + idx * kSlotSize + kSlotKey);
  const Mod* m = ModOf(key / 100);
  if (!m) return n;
  uint32_t use = m->entrance > 0 && svr2011::EntranceScriptExists(m->entrance) ? uint32_t(m->entrance) : 0;
  if (!use) {
    const uint32_t bi = svr2011::RosterIndex(base, m->base);
    if (bi < 512) {
      const uint8_t* e = base + svr2011::RosterEntry(kProfiles, kProfileSize, bi) + kEntrance;
      use = Rd16(e + 0x08) ? Rd16(e + 0x08) : Rd16(e + 0x14);  // (the base's default copy, else its current one)
    }
  }
  if (!use) return n;
  // (and the zeros healed where the editor and the next save read them: the entrance manager's copy - +16 entrance,
  // +18 champion, +20 multi-title - and the profile's +0x14 / +0x16 / +0x18; else the editor's rows showed the
  // first entrance of each list)
  auto heal = [&](uint32_t at) {
    if (!base[at] && !base[at + 1]) base[at] = uint8_t(use >> 8), base[at + 1] = uint8_t(use);
  };
  for (const uint32_t k : {16u, 18u, 20u}) heal(mgr + 36 + idx * 280 + k);
  if (const uint32_t si = svr2011::RosterIndex(base, m->slot); si < 512)
    for (const uint32_t k : {0x14u, 0x16u, 0x18u}) heal(svr2011::RosterEntry(kProfiles, kProfileSize, si) + kEntrance + k);
  static std::set<uint32_t> told;
  if (told.insert(m->slot).second)
    REXLOG_WARN("[svr2011] superstar mods: {} (id {}) - its saved entrance is 0 (an empty entrance block): entrance {} "
                "instead", m->name, m->slot, use);
  return use;
}
}  // namespace
// The entrance block CREATE AN ENTRANCE's page loads (sub_82753570(mgr, out): out = a copy of mgr+36, 280 bytes) -
// music +12, movie +14, entrance +16, champion +18, multi-title +20, created entrance flag +195. Logged on every
// device (was the test aid SVR2011_TEST_CAE_LOG): the editor backing out for some mods and a Created Superstar
// (reports a81bee, e72063, 362944) left no trace in the players' logs; with the frame's world updates.
REX_EXTERN(__imp__sub_82753570);
REX_HOOK_RAW(sub_82753570) {
  const uint32_t out = ctx.r4.u32;
  __imp__sub_82753570(ctx, base);
  static std::atomic<int> told{0};
  if (out && told.fetch_add(1) < 300)
    REXLOG_INFO("[svr2011] cae: block music {} movie {} entrance {} champion {} multi {} created {} - frame {}, {} "
                "update(s)", Rd16(base + out + 12), Rd16(base + out + 14), Rd16(base + out + 16), Rd16(base + out + 18),
                Rd16(base + out + 20), base[out + 195], svr2011::WorldFrame(), svr2011::WorldPassesThisFrame());
}

// ---- A player's own entrance per attire (docs/ENTRANCE_ATTIRES.md, "per-attire entrances")
//
// sub_82755FB8(mgr) copies each match slot's 280-byte entrance block (the character object +452: music +12, movie +14,
// entrance +16, champion +18, multi-title +20, the created entrance's 5 parts, its flag +195, the USER PLAYLIST name
// +200) into S = mgr+36+idx*280 at a match / CREATE AN ENTRANCE preview load - 3 times a match load, the slots'
// costume keys already set (step-1 runs, 23 Nov). Right after it, a slot whose superstar has the player's own block
// for the attire it wears gets that whole block: its music, movie, entrance, title entrances and created entrance all
// follow the attire. No block: as before (the profile's - attire 1's - entrance; a mod's attire<N>_entrance= through
// the getters). The blocks: <saves>\.entrances\attires.bin, written by CREATE AN ENTRANCE for attires 2-4 (step 3);
// the save itself is never changed. Mods are keyed by their folder (a mod's id moves), the rest by roster id.
// Online (lockstep / the online menus) none apply: the other game has no copy of them.
// The file: "SVRATTE1", then records {u8 who length, who ("id:297" / "mod:roman_reigns"), u8 attire 1-4, 280 bytes}.
namespace {
bool AttireLogOn() {  // (test aid SVR2011_TEST_ATTIRE_LOG: every slot's block after the copy, CAE's built block)
  static const bool on = std::getenv("SVR2011_TEST_ATTIRE_LOG") != nullptr;
  return on;
}
std::string BlockText(const uint8_t* b) {
  return "music " + std::to_string(Rd16(b + 12)) + " movie " + std::to_string(Rd16(b + 14)) + " entrance " +
         std::to_string(Rd16(b + 16)) + " champion " + std::to_string(Rd16(b + 18)) + " multi " +
         std::to_string(Rd16(b + 20)) + " created " + std::to_string(b[195]);
}
constexpr size_t kAttireBlock = 280;
struct AttireBlocks {
  fs::path file;                 // (the save's: reloaded when the save or the file changes)
  fs::file_time_type when{};
  std::map<std::pair<std::string, uint32_t>, std::vector<uint8_t>> blocks;  // (who, attire 1-4) -> block
} g_attire_blocks;

fs::path AttireBlocksFile() { return g_save_file.empty() ? fs::path() : g_save_file.parent_path() / ".entrances" / "attires.bin"; }

// A Created Superstar (ids 0-49: his save slot): his record in the live save (sub_8257A450: save + 0x13F9C + id *
// 1724; +34 set: there is one), nullptr for anyone else. +260: his profile (sub_8257BB48), +0x54C: his attires, a
// byte each (original, 1-3; the same as the .cas's in 56 of 56 saved ones).
constexpr uint32_t kSavePtr = 0x82E407B4, kCawRecords = 0x13F9C, kCawRecord = 1724, kCawIds = 50;
constexpr uint32_t kCawName = 34, kCawProfile = 260, kCawAttires = 0x54C;
uint8_t* CawRecord(uint32_t id) {
  if (id >= kCawIds || !g_memory) return nullptr;
  uint8_t* base = g_memory->virtual_membase();
  const uint32_t save = Rd32(base + kSavePtr);
  if (!save) return nullptr;
  uint8_t* r = base + save + kCawRecords + id * kCawRecord;
  return r[kCawName] ? r : nullptr;
}

// The slot's key is a superstar's: id * 100 + attire digit * 10 + 2. A Created Superstar alone in a scene - CREATE AN
// ENTRANCE's editor - has 0 as the last digit (2 in a match); an empty slot is 51200.
bool SuperstarKey(uint32_t key) { return key % 10 == 2 || (key % 10 == 0 && CawRecord(key / 100)); }

// Whose attires these are. A Created Superstar: his slot and name - another one made in the slot later has none of them.
std::string AttireWho(uint32_t id) {
  if (const uint8_t* r = CawRecord(id)) {
    const char* name = reinterpret_cast<const char*>(r + kCawName);
    return "caw:" + std::to_string(id) + ":" + std::string(name, strnlen(name, 68));
  }
  if (const Mod* m = ModOf(id)) return "mod:" + m->folder;
  return "id:" + std::to_string(id);
}

void LoadAttireBlocks() {
  const fs::path f = AttireBlocksFile();
  std::error_code ec;
  const auto when = fs::last_write_time(f, ec);
  if (f == g_attire_blocks.file && (ec ? fs::file_time_type{} : when) == g_attire_blocks.when) return;
  g_attire_blocks = {f, ec ? fs::file_time_type{} : when, {}};
  svrfmt::Bytes d;
  if (ec || !svrfmt::ReadFile(f.string(), d) || d.size() < 8 || std::memcmp(d.data(), "SVRATTE1", 8)) return;
  for (size_t at = 8; at < d.size();) {
    const size_t n = d[at];
    if (at + 1 + n + 1 + kAttireBlock > d.size()) break;
    const std::string who(reinterpret_cast<const char*>(&d[at + 1]), n);
    const uint32_t attire = d[at + 1 + n];
    const uint8_t* b = &d[at + 2 + n];
    if (attire >= 1 && attire <= 4) g_attire_blocks.blocks[{who, attire}].assign(b, b + kAttireBlock);
    at += 2 + n + kAttireBlock;
  }
  REXLOG_INFO("[svr2011] attire entrances: {} block(s) from {}", g_attire_blocks.blocks.size(), f.string());
}

bool SaveAttireBlocks() {
  const fs::path f = AttireBlocksFile();
  if (f.empty()) return false;
  svrfmt::Bytes d(8);
  std::memcpy(d.data(), "SVRATTE1", 8);
  for (const auto& [k, b] : g_attire_blocks.blocks) {
    d.push_back(uint8_t(std::min<size_t>(k.first.size(), 255)));
    d.insert(d.end(), k.first.begin(), k.first.begin() + std::min<size_t>(k.first.size(), 255));
    d.push_back(uint8_t(k.second));
    d.insert(d.end(), b.begin(), b.end());
  }
  std::error_code ec;
  fs::create_directories(f.parent_path(), ec);
  const fs::path tmp = f.string() + ".tmp";
  if (!svrfmt::WriteFile(tmp.string(), d)) return false;
  fs::rename(tmp, f, ec);
  if (ec) return false;
  g_attire_blocks.file = f;
  g_attire_blocks.when = fs::last_write_time(f, ec);
  return true;
}

// Test aid SVR2011_TEST_ATTIRE_ENTRANCE=<id>:<attire>:<entrance>[:<music>[:<movie>]]: the slot holding superstar <id>
// wears attire <attire> for the entrance (its costume key's attire digit) and a block for that attire is made from
// his own with those numbers - kept in the file as the CREATE AN ENTRANCE save will, so the proof covers it all.
void TestAttireEntrance(uint8_t* base, uint32_t mgr) {
  static const char* spec = std::getenv("SVR2011_TEST_ATTIRE_ENTRANCE");
  static bool done = false;
  if (!spec || done) return;
  unsigned id = 0, attire = 0, entrance = 0, music = 0, movie = 0;
  if (std::sscanf(spec, "%u:%u:%u:%u:%u", &id, &attire, &entrance, &music, &movie) < 3 || attire < 1 || attire > 4) return;
  const uint32_t table = Rd32(base + kSlotTable);
  for (uint32_t idx = 0; table && idx < 16; ++idx) {
    const uint32_t at = table + kSlotsAt + idx * kSlotSize + kSlotKey;
    const uint32_t key = Rd32(base + at);
    if (key / 100 != id || key % 10 != 2) continue;
    Wr32(base + at, id * 100 + (attire - 1) * 10 + 2);
    if (!entrance) {  // (<entrance> 0: only the attire - its block, if any, from the file as a player's)
      REXLOG_INFO("[svr2011] attire entrances: test - superstar {} slot {} wears attire {}", id, idx, attire);
      done = true;
      return;
    }
    std::vector<uint8_t> b(base + mgr + 36 + idx * 280, base + mgr + 36 + idx * 280 + kAttireBlock);
    auto put = [&](size_t o, unsigned v) { b[o] = uint8_t(v >> 8), b[o + 1] = uint8_t(v); };
    for (size_t o : {16u, 18u, 20u}) put(o, entrance);  // (the entrance, with or without a title)
    if (music) put(12, music);
    if (movie) put(14, movie);
    b[195] = 0;  // (not a created entrance: the number plays)
    LoadAttireBlocks();
    g_attire_blocks.blocks[{AttireWho(id), attire}] = std::move(b);
    const bool kept = SaveAttireBlocks();
    REXLOG_INFO("[svr2011] attire entrances: test - superstar {} slot {} wears attire {}, its block entrance {} music {} "
                "movie {} ({})", id, idx, attire, entrance, music, movie, kept ? "kept in the file" : "NOT written");
    done = true;
    return;
  }
}

// id -> his own block as the game last copied it (before ours): what CREATE AN ENTRANCE's save of attire 2-4 gives
// back to the game, so the save keeps attire 1's entrance.
std::map<uint32_t, std::vector<uint8_t>> g_attire_profile_blocks;

// A mod's music and titantron per attire (manifest attire<N>_music= / attire<N>_titantron=: the game's own themes and
// movies, so both games of an online match have them): the slot's block gets those numbers. Before the player's own
// blocks (AttireEntrances), which replace a block whole.
void ModAttireMedia(uint8_t* base, uint32_t mgr) {
  const uint32_t table = Rd32(base + kSlotTable);
  for (uint32_t idx = 0; table && idx < 16; ++idx) {
    const uint32_t key = Rd32(base + table + kSlotsAt + idx * kSlotSize + kSlotKey), a = key / 10 % 10;
    const Mod* m = key % 10 == 2 && a < 4 ? ModOf(key / 100) : nullptr;
    if (!m || (m->attire_music[a] <= 0 && m->attire_titantron[a] <= 0)) continue;
    uint8_t* s = base + mgr + 36 + idx * 280;
    if (m->attire_music[a] > 0) s[12] = uint8_t(m->attire_music[a] >> 8), s[13] = uint8_t(m->attire_music[a]);
    if (m->attire_titantron[a] > 0) s[14] = uint8_t(m->attire_titantron[a] >> 8), s[15] = uint8_t(m->attire_titantron[a]);
    static std::set<std::pair<uint32_t, uint32_t>> told;
    if (told.insert({key / 100, a}).second)
      REXLOG_INFO("[svr2011] superstar mods: {} attire {}: music {} titantron {}", m->name, a + 1, m->attire_music[a],
                  m->attire_titantron[a]);
  }
}

// Each slot that wears an attire with a player's own block gets it (after the game's copy).
void AttireEntrances(uint8_t* base, uint32_t mgr) {
  g_attire_player_mgr = mgr;
  g_attire_player_mask = 0;
  if (svr2011::Lockstep() || svr2011::P2POnlineMode()) return;
  TestAttireEntrance(base, mgr);
  LoadAttireBlocks();
  const uint32_t table = Rd32(base + kSlotTable);
  for (uint32_t idx = 0; table && idx < 16; ++idx) {  // (each superstar's own block, as the game copied it: the save's)
    const uint32_t key = Rd32(base + table + kSlotsAt + idx * kSlotSize + kSlotKey);
    if (SuperstarKey(key)) {
      const uint8_t* s = base + mgr + 36 + idx * 280;
      g_attire_profile_blocks[key / 100].assign(s, s + kAttireBlock);
    }
  }
  if (g_attire_blocks.blocks.empty()) return;
  for (uint32_t idx = 0; table && idx < 16; ++idx) {
    const uint32_t key = Rd32(base + table + kSlotsAt + idx * kSlotSize + kSlotKey);
    if (!SuperstarKey(key)) continue;
    const Mod* m = ModOf(key / 100);
    if (m && m->temp) continue;  // (a session's mod for this run)
    const uint32_t attire = key / 10 % 10 + 1;
    const auto it = g_attire_blocks.blocks.find({AttireWho(key / 100), attire});
    if (it == g_attire_blocks.blocks.end()) continue;
    std::memcpy(base + mgr + 36 + idx * 280, it->second.data(), kAttireBlock);
    g_attire_player_mask |= 1u << idx;
    static std::set<std::pair<uint32_t, uint32_t>> told;
    if (told.insert({key / 100, attire}).second)
      REXLOG_INFO("[svr2011] attire entrances: {} attire {}: its own entrance ({})", m ? m->name : std::to_string(key / 100),
                  attire, BlockText(it->second.data()));
  }
}
// CREATE AN ENTRANCE's save of attire 2-4 (EASY CREATION's SAVE doesn't go through sub_828714E8): the superstar's
// profile entrance block (profile +0x1C0, 284 bytes; +4 the 280 the live copies hold) as it was when the editor
// opened on the attire, watched once a pad read (AttireSaveWatch); when the game's save writes the edit into it, the
// edit goes to attires.bin as the attire's own and the profile gets its block back - attire 1's entrance as it was.
struct AttireWatch {
  uint32_t id = 0, attire = 0;
  std::vector<uint8_t> before;  // (284)
} g_attire_watch;
uint8_t* g_attire_watch_base = nullptr;
std::mutex g_attire_watch_mu;

uint8_t* ProfileEntrance(uint8_t* base, uint32_t id) {
  if (uint8_t* r = CawRecord(id)) return r + kCawProfile + kEntrance;  // (no roster index: his profile is in his record)
  const uint32_t i = svr2011::RosterIndex(base, id);
  return i < 512 ? base + svr2011::RosterEntry(kProfiles, kProfileSize, i) + kEntrance : nullptr;
}

void WatchAttireSave(uint8_t* base, uint32_t id, uint32_t attire) {
  std::lock_guard<std::mutex> lock(g_attire_watch_mu);
  if (g_attire_watch.id == id && g_attire_watch.attire == attire) return;
  uint8_t* e = ProfileEntrance(base, id);
  if (!e) return;
  g_attire_watch = {id, attire, std::vector<uint8_t>(e, e + 284)};
  g_attire_watch_base = base;
  REXLOG_INFO("[svr2011] cae attire: watching superstar {}'s entrance for the save of attire {}", id, attire);
}
}  // namespace
namespace svr2011 {
void AttireSaveWatch() {
  std::lock_guard<std::mutex> lock(g_attire_watch_mu);
  if (!g_attire_watch.attire || !g_attire_watch_base) return;
  if (!CaeAttireChosen(g_attire_watch.id) || CaeAttireChosen(g_attire_watch.id) == 1) {  // (the choice ended)
    g_attire_watch = {};
    return;
  }
  uint8_t* e = ProfileEntrance(g_attire_watch_base, g_attire_watch.id);
  if (!e || !std::memcmp(e, g_attire_watch.before.data(), 284)) return;
  // (the save wrote the edit: it is the attire's own; the profile keeps attire 1's)
  LoadAttireBlocks();
  g_attire_blocks.blocks[{AttireWho(g_attire_watch.id), g_attire_watch.attire}].assign(e + 4, e + 4 + kAttireBlock);
  const std::string edit = BlockText(e + 4);
  const bool kept = SaveAttireBlocks();
  std::memcpy(e, g_attire_watch.before.data(), 284);
  REXLOG_INFO("[svr2011] attire entrances: CREATE AN ENTRANCE saved superstar {} attire {} as its own entrance ({}){} - "
              "attire 1's stays ({})", g_attire_watch.id, g_attire_watch.attire, edit, kept ? "" : " - NOT written",
              BlockText(e + 4));
}

// The save about to be written (sub_827235D8): a Created Superstar's slot that is empty in it is one the player deleted -
// its attires' entrances go too, so one made in the slot later, of the same name too, starts without them. An edit or
// an overwrite leaves the slot filled.
void ForgetDeletedCaws(const uint8_t* base) {
  std::lock_guard<std::mutex> lock(g_attire_watch_mu);
  const uint32_t save = Rd32(base + kSavePtr);
  if (!save) return;
  LoadAttireBlocks();
  std::string gone;
  for (auto it = g_attire_blocks.blocks.begin(); it != g_attire_blocks.blocks.end();) {
    unsigned id = 0;
    if (std::sscanf(it->first.first.c_str(), "caw:%u:", &id) == 1 && id < kCawIds &&
        !base[save + kCawRecords + id * kCawRecord + kCawName]) {
      gone += (gone.empty() ? "" : ", ") + it->first.first + " attire " + std::to_string(it->first.second);
      it = g_attire_blocks.blocks.erase(it);
    } else {
      ++it;
    }
  }
  if (gone.empty()) return;
  const bool kept = SaveAttireBlocks();
  REXLOG_INFO("[svr2011] attire entrances: deleted Created Superstar(s) - their attires' entrances removed ({}){}", gone,
              kept ? "" : " - NOT written");
}
}  // namespace svr2011
REX_EXTERN(__imp__sub_82755FB8);
REX_HOOK_RAW(sub_82755FB8) {
  const uint32_t mgr = ctx.r3.u32;
  __imp__sub_82755FB8(ctx, base);
  if (!mgr) return;
  // (CREATE AN ENTRANCE - its slot 0 the only superstar - makes the attire its popup's row took: the slot wears it,
  // so the layer below gives it that attire's own block and SAVE keeps the edit for it; a match ends the choice)
  if (const uint32_t table = Rd32(base + kSlotTable)) {
    const uint32_t at0 = table + kSlotsAt + kSlotKey, key0 = Rd32(base + at0);
    const bool alone = !SuperstarKey(Rd32(base + table + kSlotsAt + kSlotSize + kSlotKey));
    if (SuperstarKey(key0) && alone) {
      if (const uint32_t a = svr2011::CaeAttireChosen(key0 / 100); a > 1) {
        if (key0 / 10 % 10 != a - 1) {
          Wr32(base + at0, key0 / 100 * 100 + (a - 1) * 10 + key0 % 10);
          REXLOG_INFO("[svr2011] cae attire: superstar {} wears attire {} in the editor", key0 / 100, a);
        }
        WatchAttireSave(base, key0 / 100, a);
      }
    } else if (!alone) {
      svr2011::CaeAttireEnd();
    }
  }
  ModAttireMedia(base, mgr);
  AttireEntrances(base, mgr);
  if (!AttireLogOn()) return;
  const uint32_t table = Rd32(base + kSlotTable);
  for (uint32_t idx = 0; idx < 16; ++idx) {
    const uint32_t key = table ? Rd32(base + table + kSlotsAt + idx * kSlotSize + kSlotKey) : 0;
    const uint8_t* s = base + mgr + 36 + idx * 280;
    if (SuperstarKey(key))
      REXLOG_INFO("[svr2011] attire entrances: slot {} key {} (id {} attire {} kind {}): {}", idx, key, key / 100,
                  key / 10 % 10 + 1, key % 10, BlockText(s));
  }
}
// The entrance music the game starts: sub_8277C2A0(scene, idx) returns slot idx's music number for the entrance scene
// (sub_82757408 -> sub_82756468: S+12, -1 = none) as it starts it - logged per slot, so a muted test shows the music
// a block gave (254 = USER PLAYLIST: music.cpp's "user music: playing <file>" names the song).
// CREATE AN ENTRANCE's EASY / ADVANCED popup: sub_8245E6B8(screen) sets it up (screen +72..+84 its rows' state, +100
// its cursor) - when, for which screen (the per-attire research: its labels and how it closes).
namespace {
std::atomic<uint32_t> g_cae_popup_screen{0};
std::atomic<int64_t> g_cae_popup_at{0};
}  // namespace
namespace svr2011 {
bool CaePopupRecent(uint32_t* screen, double secs) {
  const uint32_t s = g_cae_popup_screen.load();
  if (!s) return false;
  const int64_t now = std::chrono::steady_clock::now().time_since_epoch().count();
  const double age = double(now - g_cae_popup_at.load()) * std::chrono::steady_clock::period::num /
                     std::chrono::steady_clock::period::den;
  if (screen) *screen = s;
  return age < secs;
}

// Test aid SVR2011_TEST_CAE_SPRITES=<file>: the popup's sprites, to draw the ATTIRE row with the game's own (the
// Universe EDIT pages' way: a layout's groups are "set records" - +76 sprite count, +112 the array of 256-byte sprites,
// a sprite's name at +96, texture +80, x +4, y +8, text scale +12/+16, width +20, height +24, rgba +40..+52, child set
// +192, hidden +196, text +216). Once, a second after the popup is up: every set record reachable from its screen
// object (three pointer steps, committed memory only) with each sprite, written to the file.
void CaePopupSpriteDump(uint8_t* base) {
  static const char* file = std::getenv("SVR2011_TEST_CAE_SPRITES");
  static bool done = false;
  uint32_t screen = 0;
  if (!file || done || !CaePopupRecent(&screen, 30.0) || CaePopupRecent(nullptr, 1.0)) return;
  done = true;
  auto ok = [&](uint32_t a, uint32_t n) { return a >= 0x40000000u && !(a & 3) && Committed(a) && Committed(a + n - 1); };
  auto f32 = [&](uint32_t a) {
    const uint32_t u = Rd32(base + a);
    float v;
    std::memcpy(&v, &u, 4);
    return v;
  };
  auto str = [&](uint32_t a, size_t max) {
    std::string s;
    for (size_t i = 0; i < max && ok(uint32_t(a + i) & ~3u, 4); ++i) {
      const char c = char(base[a + i]);
      if (!c) break;
      s += (c >= 0x20 && c < 0x7F) ? c : '?';
    }
    return s;
  };
  auto is_set = [&](uint32_t p) {
    if (!ok(p, 128)) return false;
    const uint32_t n = Rd32(base + p + 76), arr = Rd32(base + p + 112);
    if (n < 1 || n > 200 || !ok(arr, n * 256)) return false;
    for (uint32_t i = 0; i < n && i < 64; ++i) {
      const uint32_t sp = arr + i * 256, t = Rd32(base + sp + 216);
      if (str(sp + 96, 16).size() >= 2 || (t && ok(t, 4) && !str(t, 8).empty())) return true;
    }
    return false;
  };
  std::string out = "popup screen " + std::to_string(screen) + "\n";
  std::set<uint32_t> printed;  // (a set once, however it is reached)
  std::set<uint32_t> layouts;  // (a layout once)
  std::map<uint32_t, uint32_t> group_of;  // sprite array -> its group (the last layout dumped)
  auto layout_groups = [&](uint32_t p) -> uint32_t {  // (valid group entries of a layout's table at +12; 0: not one)
    if (!ok(p, 16)) return 0;
    const uint32_t t = Rd32(base + p + 12);
    if (!ok(t, 12 * 8)) return 0;
    uint32_t good = 0;
    for (uint32_t g = 0; g < 160 && ok(t + g * 12, 12); ++g) {
      const uint32_t n = Rd32(base + t + g * 12), arr = Rd32(base + t + g * 12 + 4);
      if (n >= 1 && n <= 512 && ok(arr, n * 256) && str(arr + 96, 16).size() >= 2) ++good;
    }
    return good >= 3 ? good : 0;
  };
  auto dump_layout = [&](uint32_t lay, const std::string& at) {
    const uint32_t t = Rd32(base + lay + 12);
    char line[220];
    std::snprintf(line, sizeof line, "\nLAYOUT %08X (%s) first word %08X group table %08X\n", lay, at.c_str(), Rd32(base + lay), t);
    out += line;
    group_of.clear();
    for (uint32_t g = 0; g < 160 && ok(t + g * 12, 12); ++g) {
      const uint32_t n = Rd32(base + t + g * 12), arr = Rd32(base + t + g * 12 + 4);
      if (n < 1 || n > 512 || !ok(arr, n * 256)) continue;
      group_of[arr] = g;
      std::snprintf(line, sizeof line, " group %u count %u array %08X\n", g, n, arr);
      out += line;
      for (uint32_t i = 0; i < n && i < 96; ++i) {
        const uint32_t sp = arr + i * 256, tx = Rd32(base + sp + 216), child = Rd32(base + sp + 192);
        std::snprintf(line, sizeof line,
                      "   %2u %-16s tex %-12s x %7.1f y %7.1f w %7.1f h %6.1f sc %.2f/%.2f rgba %.2f %.2f %.2f %.2f hid %u",
                      i, str(sp + 96, 16).c_str(), str(sp + 80, 12).c_str(), f32(sp + 4), f32(sp + 8), f32(sp + 20),
                      f32(sp + 24), f32(sp + 12), f32(sp + 16), f32(sp + 40), f32(sp + 44), f32(sp + 48), f32(sp + 52),
                      Rd32(base + sp + 196));
        out += line;
        if (child && ok(child, 128)) {  // (a container: its set record and the group it draws)
          const uint32_t carr = Rd32(base + child + 112);
          std::snprintf(line, sizeof line, " set %08X(+76 %u +112 %08X)", child, Rd32(base + child + 76), carr);
          out += line;
        }
        if (tx && ok(tx, 4)) out += std::string(" text \"") + str(tx, 48) + "\"";
        out += "\n";
      }
    }
    // (which group each container's set draws, now that every array is known)
    for (uint32_t g = 0; g < 160 && ok(t + g * 12, 12); ++g) {
      const uint32_t n = Rd32(base + t + g * 12), arr = Rd32(base + t + g * 12 + 4);
      if (n < 1 || n > 512 || !ok(arr, n * 256)) continue;
      for (uint32_t i = 0; i < n && i < 96; ++i) {
        const uint32_t child = Rd32(base + arr + i * 256 + 192);
        if (!child || !ok(child, 128)) continue;
        const auto it = group_of.find(Rd32(base + child + 112));
        if (it != group_of.end()) {
          std::snprintf(line, sizeof line, " link: group %u sprite %u (%s) -> set %08X -> group %u\n", g, i,
                        str(arr + i * 256 + 96, 16).c_str(), child, it->second);
          out += line;
        }
      }
    }
  };
  std::set<uint32_t> seen{screen};
  std::vector<std::pair<uint32_t, std::string>> todo{{screen, "screen"}};
  size_t sets = 0;
  for (size_t k = 0; k < todo.size() && k < 4000; ++k) {
    const auto [obj, path] = todo[k];
    const int depth = int(std::count(path.begin(), path.end(), '>'));
    for (uint32_t off = 0; off < 0x800 && ok(obj + off, 4); off += 4) {
      const uint32_t p = Rd32(base + obj + off);
      if (!ok(p, 4) || seen.count(p)) continue;
      seen.insert(p);
      char hop[24];
      std::snprintf(hop, sizeof hop, "+%X>", off);
      const std::string here = path + hop;
      if (layout_groups(p) && layouts.insert(p).second) dump_layout(p, here);
      if (is_set(p)) {
        // (the set and, through each sprite's child set (+192), the whole tree under it)
        std::function<void(uint32_t, const std::string&, int)> dump = [&](uint32_t set, const std::string& at, int level) {
          if (level > 10 || !is_set(set) || !printed.insert(set).second) return;
          ++sets;
          const uint32_t n = Rd32(base + set + 76), arr = Rd32(base + set + 112);
          char line[200];
          std::snprintf(line, sizeof line, "\n%*sset %08X (%s) count %u array %08X\n", level * 2, "", set, at.c_str(), n, arr);
          out += line;
          out += std::string(size_t(level) * 2 + 2, ' ') + "words:";
          for (uint32_t w = 0; w < 0x90; w += 4) {
            char word[16];
            std::snprintf(word, sizeof word, " %X=%08X", w, Rd32(base + set + w));
            out += word;
          }
          out += "\n";
          for (uint32_t i = 0; i < n; ++i) {
            const uint32_t sp = arr + i * 256, t = Rd32(base + sp + 216), child = Rd32(base + sp + 192);
            std::snprintf(line, sizeof line,
                          "%*s%2u %-16s tex %-12s x %7.1f y %7.1f w %7.1f h %6.1f sc %.2f/%.2f rgba %.2f %.2f %.2f %.2f "
                          "hid %u",
                          level * 2 + 2, "", i, str(sp + 96, 16).c_str(), str(sp + 80, 12).c_str(), f32(sp + 4), f32(sp + 8),
                          f32(sp + 20), f32(sp + 24), f32(sp + 12), f32(sp + 16), f32(sp + 40), f32(sp + 44), f32(sp + 48),
                          f32(sp + 52), Rd32(base + sp + 196));
            out += line;
            if (t && ok(t, 4)) out += " text \"" + str(t, 48) + "\"";
            out += "\n";
            if (child && child != set && ok(child, 128)) dump(child, at + "[" + std::to_string(i) + "]", level + 1);
          }
        };
        dump(p, here, 0);
      }
      if (depth < 4) todo.push_back({p, here});
    }
  }
  if (FILE* f = std::fopen(file, "wb")) {
    std::fwrite(out.data(), 1, out.size(), f);
    std::fclose(f);
  }
  REXLOG_INFO("[svr2011] cae attire: popup sprite dump - {} layout(s), {} set record(s), {} objects looked at -> {}",
              layouts.size(), sets, seen.size(), file);
}
}  // namespace svr2011
// ---- The ATTIRE row in the game's own sprites (per-attire entrances)
//
// The select screen's layout (screen +0x114; groups: layout +12, entries {count, sprite array}) holds the EASY /
// ADVANCED popup as group 26 (7 sprites: frame "wideuse12_CAE" h 52, bars "wideuse02_01/02" and highlights
// "wideuse13_01/02" at y -10 / +10, texts "font000_01/02") and the game's own 3-row popup as group 27 (10 sprites:
// frame h 70, rows at y -19 / 0 / +19). A container's set record (+76 count, +112 array) draws group 26. While the
// popup is up that set draws a copy of ours: the game's 7 sprites in their places (the game sets them by index) on
// group 27's geometry, then its third bar, highlight (hidden: never the cursor's) and text, "< ATTIRE n >". The game's
// array is put back the moment the popup closes, with what the game wrote into the copy meanwhile (the Universe EDIT
// pages' method: docs/EXTRA_UNIVERSE.md 18).
namespace {
constexpr uint32_t kRec = 256;
struct AttireRowCopy {
  uint32_t buffer = 0, text = 0;  // (guest memory: 10 sprites; the row's text)
  uint32_t set = 0, at = 0, count = 0;
  bool on = false;
  std::vector<uint8_t> shown;  // (the game's 7 as we left them)
  uint32_t told = 0;
} g_attire_row;

void AttireRowRelease(uint8_t* base) {
  AttireRowCopy& c = g_attire_row;
  if (!c.on) return;
  const uint8_t* ours = base + c.buffer;
  for (uint32_t i = 0; i < c.count * kRec; ++i)
    if (ours[i] != c.shown[i]) base[c.at + i] = ours[i];
  Wr32(base + c.set + 76, c.count);
  Wr32(base + c.set + 112, c.at);
  c.on = false;
}

std::string SpriteName(uint8_t* base, uint32_t sprite) {
  std::string s;
  for (uint32_t i = 0; i < 16 && base[sprite + 96 + i]; ++i) s += char(base[sprite + 96 + i]);
  return s;
}

// The popup's group 26 / 27 and the set record drawing 26 (0: not this screen's layout as expected).
bool AttireRowFind(uint8_t* base, uint32_t screen, uint32_t& set, uint32_t& g26, uint32_t& g27) {
  auto ok = [&](uint32_t a, uint32_t n) { return a >= 0x40000000u && !(a & 3) && Committed(a) && Committed(a + n - 1); };
  const uint32_t layout = ok(screen + 0x114, 4) ? Rd32(base + screen + 0x114) : 0;
  const uint32_t t = layout && ok(layout + 12, 4) ? Rd32(base + layout + 12) : 0;
  if (!t || !ok(t, 160 * 12)) return false;
  g26 = Rd32(base + t + 26 * 12 + 4), g27 = Rd32(base + t + 27 * 12 + 4);
  if (Rd32(base + t + 26 * 12) != 7 || Rd32(base + t + 27 * 12) != 10 || !ok(g26, 7 * kRec) || !ok(g27, 10 * kRec) ||
      SpriteName(base, g26) != "wideuse12_CAE" || SpriteName(base, g27) != "wideuse12_CAE")
    return false;
  for (uint32_t g = 0; g < 160; ++g) {  // (the container whose set record draws group 26)
    const uint32_t n = Rd32(base + t + g * 12), arr = Rd32(base + t + g * 12 + 4);
    if (n < 1 || n > 512 || !ok(arr, n * kRec)) continue;
    for (uint32_t i = 0; i < n; ++i) {
      const uint32_t s = Rd32(base + arr + i * kRec + 192);
      if (s && ok(s, 128) && Rd32(base + s + 112) == g26 && Rd32(base + s + 76) == 7) {
        set = s;
        return true;
      }
    }
  }
  return false;
}
}  // namespace
namespace svr2011 {
void CaeAttireSprites(uint8_t* base) {
  AttireRowCopy& c = g_attire_row;
  uint32_t attire = 1, mask = 1, screen = 0;
  const bool up = CaeAttireRow(&attire, &mask) && CaePopupRecent(&screen, 300.0) && screen;
  if (!up) {
    AttireRowRelease(base);
    return;
  }
  if (!c.on) {
    uint32_t set = 0, g26 = 0, g27 = 0;
    if (!AttireRowFind(base, screen, set, g26, g27)) {
      if (c.told++ < 3) REXLOG_WARN("[svr2011] cae attire: the popup's layout isn't as expected - no ATTIRE row");
      return;
    }
    if (!c.buffer) c.buffer = g_memory->SystemHeapAlloc(10 * kRec, 0x10);
    if (!c.text) c.text = g_memory->SystemHeapAlloc(32, 0x10);
    if (!c.buffer || !c.text) return;
    c.set = set, c.at = g26, c.count = 7;
    uint8_t* b = base + c.buffer;
    std::memcpy(b, base + g26, 7 * kRec);
    // (the game's 7 on the 3-row geometry: frame size, rows 1 and 2 at group 27's places)
    auto place = [&](uint32_t mine, uint32_t theirs) {
      std::memcpy(b + mine * kRec + 4, base + g27 + theirs * kRec + 4, 8);  // (x, y)
    };
    std::memcpy(b + 20, base + g27 + 20, 8);  // (the frame's width and height)
    place(1, 1), place(2, 2), place(3, 4), place(4, 5), place(5, 7), place(6, 8);
    // (the third row: the 3-row popup's own bar, highlight and text)
    std::memcpy(b + 7 * kRec, base + g27 + 3 * kRec, kRec);
    std::memcpy(b + 8 * kRec, base + g27 + 6 * kRec, kRec);
    std::memcpy(b + 9 * kRec, base + g27 + 9 * kRec, kRec);
    Wr32(b + 8 * kRec + 196, 1);  // (the highlight: never the cursor's row)
    Wr32(b + 9 * kRec + 196, 0);
    Wr32(b + 9 * kRec + 216, c.text);
    c.shown.assign(b, b + 7 * kRec);
    Wr32(base + set + 76, 10);
    Wr32(base + set + 112, c.buffer);
    c.on = true;
    REXLOG_INFO("[svr2011] cae attire: the popup drawn as the game's 3-row one with the ATTIRE row (set {:08X})", set);
  }
  // (the text: arrows when he has another attire)
  char text[32];
  if (mask & ~(1u << (attire - 1))) std::snprintf(text, sizeof text, "<  ATTIRE %u  >", attire);
  else std::snprintf(text, sizeof text, "ATTIRE %u", attire);
  std::memcpy(base + c.text, text, std::strlen(text) + 1);
}
}  // namespace svr2011
REX_EXTERN(__imp__sub_8245E6B8);
REX_HOOK_RAW(sub_8245E6B8) {
  const uint32_t screen = ctx.r3.u32;
  __imp__sub_8245E6B8(ctx, base);
  if (!screen) return;
  g_cae_popup_screen = screen;
  g_cae_popup_at = std::chrono::steady_clock::now().time_since_epoch().count();
  // (the attire row under it: the superstar's own attires - a mod's, a Created Superstar's, else the game's and DLC
  // pacs', plus attire mods'. Report 1f610c: a Created Superstar's were looked for in a pac and only attire 1 showed)
  if (const uint32_t id = g_cae_picked.load(); id != kNoPick && !svr2011::P2POnlineMode()) {
    const Mod* m = ModOf(id);
    uint32_t mask = 0;
    if (const uint8_t* r = m ? nullptr : CawRecord(id)) {
      for (uint32_t a = 0; a < 4; ++a)
        if (r[kCawAttires + a]) mask |= 1u << a;
    } else {
      mask = m ? (1u << std::clamp<uint32_t>(m->attires, 1, 4)) - 1 : OwnAttires(id);
    }
    for (uint32_t a = 0; a < 4; ++a)
      if (AttireModOf(id, a)) mask |= 1u << a;
    svr2011::CaeAttirePopup(id, mask | 1);
  }
  if (AttireLogOn())
    REXLOG_INFO("[svr2011] attire entrances: cae popup on screen {:08X} - +72 {} +76 {} +80 {} +84 {} +100 {}", screen,
                Rd32(base + screen + 72), Rd32(base + screen + 76), Rd32(base + screen + 80), Rd32(base + screen + 84),
                Rd32(base + screen + 100));
}

REX_EXTERN(__imp__sub_8277C2A0);
REX_HOOK_RAW(sub_8277C2A0) {
  const int32_t idx = ctx.r4.s32;
  __imp__sub_8277C2A0(ctx, base);
  static int32_t last_idx = -2;
  static uint32_t last_music = ~0u;
  if (idx >= 0 && idx < 16 && (idx != last_idx || ctx.r3.u32 != last_music))  // (r4 isn't always a slot)
    REXLOG_INFO("[svr2011] entrance music: slot {} starts music {}", idx, ctx.r3.u32 & 0xFFFF);
  last_idx = idx, last_music = ctx.r3.u32;
}

// CREATE AN ENTRANCE's SAVE: sub_828714E8(cae, out) builds the edited block into out (cae+4860, its finish step in
// sub_828721A0 - only on SAVE), which the game then writes to the superstar's profile. For attire 2-4 (CAE's slot 0
// wears it) the edited block is the attire's own: kept in attires.bin, and out gets the superstar's own block back
// (as the game copied it at the editor's load), so the save keeps attire 1's entrance as it was.
REX_EXTERN(__imp__sub_828714E8);
REX_HOOK_RAW(sub_828714E8) {
  const uint32_t cae = ctx.r3.u32, out = ctx.r4.u32;
  __imp__sub_828714E8(ctx, base);
  if (!out) return;
  const uint32_t table = Rd32(base + kSlotTable);
  const uint32_t key = table ? Rd32(base + table + kSlotsAt + kSlotKey) : 0;
  if (AttireLogOn())
    REXLOG_INFO("[svr2011] attire entrances: cae {:08X} built its block (slot 0 key {}: id {} attire {}): {}", cae, key,
                key / 100, key / 10 % 10 + 1, BlockText(base + out));
  const uint32_t id = key / 100, attire = key / 10 % 10 + 1;
  if (!SuperstarKey(key) || attire < 2 || attire > 4 || svr2011::P2POnlineMode()) return;
  const Mod* m = ModOf(id);
  if (m && m->temp) return;
  LoadAttireBlocks();
  std::vector<uint8_t> own(base + out, base + out + kAttireBlock);
  const std::string block_text = BlockText(own.data());
  g_attire_blocks.blocks[{AttireWho(id), attire}] = std::move(own);
  const bool kept = SaveAttireBlocks();
  // (the superstar's own block back for the game's save: as copied at the editor's load, else his live one)
  const auto it = g_attire_profile_blocks.find(id);
  if (it != g_attire_profile_blocks.end()) {
    std::memcpy(base + out, it->second.data(), kAttireBlock);
  } else if (const uint32_t who = Rd32(base + cae + 4284)) {
    const auto saved = ctx;
    ctx.r3.u64 = who;
    sub_828B6938(ctx, base);
    const uint32_t ch = ctx.r3.u32;
    ctx = saved;
    if (ch) std::memmove(base + out, base + ch + 452, kAttireBlock);
  }
  REXLOG_INFO("[svr2011] attire entrances: CREATE AN ENTRANCE saved {} attire {} as its own entrance ({}){} - attire 1's "
              "stays ({})", m ? m->name : std::to_string(id), attire, block_text, kept ? "" : " - NOT written",
              BlockText(base + out));
}

// The entrance queue (six 68-byte places at *(0x82E3DDFC) + 5872: +0 the kind, 0 none and above 4 left out; +8 the first one's look, +38 his slot),
// told as it is made (sub_828C3EA8) and again as the match is about to play it (sub_8275ED10). In a few starts in a hundred only ONE man's
// entrance plays (baseline: 12 of 450, 22-30 Dec 2026; stock entrances too, either man's): the two lines say whether the other was ever in the
// queue, or was lost between. With it what the making reads of each person (52 bytes at + 132: +8 his kind, +13 his team, +16 his look). Changes nothing.
namespace {
void TellEntranceQueue(const uint8_t* base, const char* when) {
  const uint32_t match = Rd32(base + 0x82E3DDFC);
  static int told = 0;
  if (!match || told >= 80) return;
  ++told;
  std::string line, people;
  int plays = 0;
  for (uint32_t k = 0; k < 6; ++k) {
    const uint8_t* e = base + match + 5872 + 68 * k;
    const uint32_t kind = Rd32(e), who = Rd32(e + 8);
    if (kind >= 1 && kind <= 4) ++plays;
    if (kind || who != 51200) line += fmt::format(" {}:kind {} look {} slot {}", k, kind, who, int(int8_t(e[38])));
    const uint8_t* p = base + match + 132 + 52 * k;
    if (Rd32(p + 16) != 51200) people += fmt::format(" {}:kind {} team {} look {}", k, Rd32(p + 8), int(int8_t(p[13])), Rd32(p + 16));
  }
  REXLOG_INFO("[svr2011] entrances {}: {} in the queue -{}; people -{}", when, plays, line.empty() ? " none" : line, people.empty() ? " none" : people);
}
}  // namespace
REX_EXTERN(__imp__sub_828C3EA8);
REX_HOOK_RAW(sub_828C3EA8) {
  __imp__sub_828C3EA8(ctx, base);
  TellEntranceQueue(base, "made");
}
REX_EXTERN(__imp__sub_8275ED10);
REX_HOOK_RAW(sub_8275ED10) {
  TellEntranceQueue(base, "to play");
  __imp__sub_8275ED10(ctx, base);
}

REX_EXTERN(__imp__sub_82756538);
REX_HOOK_RAW(sub_82756538) {
  const uint32_t mgr = ctx.r3.u32, idx = ctx.r4.u32, part = ctx.r5.u32;
  __imp__sub_82756538(ctx, base);
  if (part == 0 && ctx.r3.u32 != 0) {
    const auto r = ctx.r3;
    if (const int n = EntranceForAttire(ctx, base, mgr, idx, true); n > 0) ctx.r3.u64 = uint32_t(n);
    else ctx.r3 = r;
  }
  // (a number whose mod is gone: cae_mod_motions.cpp; a mod's empty saved entrance: ModZeroEntrance)
  ctx.r3.u64 = svr2011::EntranceFallback(base, mgr, idx, int(part), ctx.r3.u32);
  if (part == 0) ctx.r3.u64 = ModZeroEntrance(base, mgr, idx, ctx.r3.u32);
  // (the number each slot's scene part plays - a created entrance's are 10000+; each number once a slot and part, on
  // every device: see sub_82753570's)
  static std::set<uint64_t> told;  // (300 lines a run at most)
  if (idx < 16 && told.size() < 300 && told.insert(uint64_t(mgr) << 32 | uint64_t(idx) << 28 | uint64_t(part & 0xFF) << 20 | (ctx.r3.u32 & 0xFFFFF)).second)
    REXLOG_INFO("[svr2011] cae: slot {} part {} plays {} (created {})", idx, part, ctx.r3.u32,
                base[mgr + 36 + idx * 280 + 195]);
}
// (test aid SVR2011_TEST_CAE_LOG: a team's entrance as the match asks it - sub_823373A8(mgr, idx) reads the team
// record's tag or trio entrance (TEAM MANAGER's ENTRANCE SETTING); its slots ask no singles number then)
REX_EXTERN(__imp__sub_823373A8);
REX_HOOK_RAW(sub_823373A8) {
  const uint32_t idx = ctx.r4.u32;
  __imp__sub_823373A8(ctx, base);
  static const bool on = std::getenv("SVR2011_TEST_CAE_LOG") != nullptr;
  static int told = 0;
  if (on && told++ < 24) REXLOG_INFO("[svr2011] cae: slot {} team entrance {}", idx, ctx.r3.u32 & 0xFFFF);
}
REX_EXTERN(__imp__sub_82756718);
REX_HOOK_RAW(sub_82756718) {
  const uint32_t mgr = ctx.r3.u32, idx = ctx.r4.u32;
  __imp__sub_82756718(ctx, base);
  const auto r = ctx.r3;
  if (const int n = EntranceForAttire(ctx, base, mgr, idx, false); n > 0) ctx.r3.u64 = uint32_t(n);
  else ctx.r3 = r;
  ctx.r3.u64 = svr2011::EntranceFallback(base, mgr, idx, -1, ctx.r3.u32);
  ctx.r3.u64 = ModZeroEntrance(base, mgr, idx, ctx.r3.u32);
}
REX_EXTERN(__imp__sub_82756768);
REX_HOOK_RAW(sub_82756768) {
  const uint32_t mgr = ctx.r3.u32, idx = ctx.r4.u32;
  __imp__sub_82756768(ctx, base);
  const auto r = ctx.r3;
  if (const int n = EntranceForAttire(ctx, base, mgr, idx, false); n > 0) ctx.r3.u64 = uint32_t(n);
  else ctx.r3 = r;
  ctx.r3.u64 = svr2011::EntranceFallback(base, mgr, idx, -1, ctx.r3.u32);
  ctx.r3.u64 = ModZeroEntrance(base, mgr, idx, ctx.r3.u32);
}

// Victory scenes (docs/VICTORY_SCENES.md): after the match the winner's scene is a script EVP? n from
// pac\evt\Winning*.pac, queued in the entrance queue (*(0x82E3DDFC) + 5872) at +416 and started by
// sub_8275DEE0: 6000 + id for the 26 superstars who have their own (6139 John Cena), else a generic one (7000-7107
// the singles and divas ones; tag, trio, manager, title and match-type scenes are 7150+ and 8000+). A mod's
// victory= (a superstar mod, or an attire mod for that attire, with or without a model) replaces a singles scene
// with any scene that exists - another superstar's, a generic one or a pack's own (pacentry EVPx <n>).
namespace {
constexpr uint32_t kQueue = 5872, kVictoryAt = 416, kFighters = 0x82E3CC50, kPerson = 1156, kLost = 447,
                   kBeatenBy = 448;
int VictoryOfWinner(const uint8_t* base, uint32_t table, uint32_t* key_out) {
  for (uint32_t i = 0; i < 8; ++i) {
    const uint32_t c = Rd32(base + kFighters + i * 4);
    if (!c || !base[c + kLost]) continue;
    const uint32_t person = base[c + kBeatenBy];
    if (person >= 16) return -1;
    const uint32_t key = Rd32(base + table + kSlotsAt + person * kSlotSize + kSlotKey), attire = key / 10 % 10;
    *key_out = key;
    if (const Mod* m = ModOf(key / 100)) return m->victory;
    if (const AttireMod* am = AttireModOf(key / 100, attire); am && am->victory > 0) return am->victory;
    const auto it = g_attire_victory_only.find({key / 100, attire});
    return it != g_attire_victory_only.end() ? it->second : -1;
  }
  return -1;
}
}  // namespace
REX_EXTERN(__imp__sub_8275DEE0);
REX_HOOK_RAW(sub_8275DEE0) {
  if (const uint32_t table = Rd32(base + kSlotTable)) {
    uint8_t* at = base + table + kQueue + kVictoryAt;
    const uint32_t now = Rd32(at);
    uint32_t key = 0;
    const int want = now >= 6000 && now <= 7107 ? VictoryOfWinner(base, table, &key) : -1;
    if (now >= 6000 && now <= 7107)
      REXLOG_INFO("[svr2011] victory: scene {} for superstar {} attire {}", now, key / 100, key / 10 % 10 + 1);
    if (want > 0 && uint32_t(want) != now) {
      if (svr2011::EntranceScriptExists(want)) {
        Wr32(at, uint32_t(want));
        REXLOG_INFO("[svr2011] victory: superstar {} attire {}: scene {} instead of {}", key / 100, key / 10 % 10 + 1, want, now);
      } else {
        REXLOG_WARN("[svr2011] victory: superstar {}: victory={} has no script - the game's {} plays", key / 100, want, now);
      }
    }
  }
  __imp__sub_8275DEE0(ctx, base);
}

// Audio events by name (sub_82BEC030(name, ...)): a mod's own announcer
// event ("Play_RA_xx_MOD_<id>_<category>", WriteCallNames) plays its
// recorded name instead (the game's sound engine has no such event: silent).
REX_EXTERN(__imp__sub_82BEC030);
REX_HOOK_RAW(sub_82BEC030) {
  std::string logged;  // (SVR2011_TEST_SOUND_LOG: this event's name)
  if (ctx.r3.u32 >= 0x10000) {
    const char* e = reinterpret_cast<const char*>(base + ctx.r3.u32);
    // Entrance music with a live vocal: R-Truth's entrance posts
    // "Play_MUS_0272_2_0_RTruthVO" (Music.pck: two streamed sounds - the
    // theme, as "Play_MUS_0272_2_0" plays it, and his vocal), then at once
    // "Pause_start" on the same object and "Pause_Resume" a moment later. The
    // theme's stream is still opening when the pause comes and stays paused:
    // only the vocal played (B20; level 0.04 = crowd only, 0.07-0.08 with the
    // theme). The pause right after such an event is not passed on (the
    // pause/resume pair is a fraction of a second; a resume of a sound that
    // isn't paused does nothing): theme and vocal both play.
    static uint32_t vo_object = 0;
    static auto vo_at = std::chrono::steady_clock::time_point{};
    if (!std::strncmp(e, "Play_MUS_", 9)) {
      const size_t n = std::strlen(e);
      vo_object = n > 3 && !std::strcmp(e + n - 2, "VO") ? ctx.r4.u32 : 0;
      vo_at = std::chrono::steady_clock::now();
    } else if (vo_object && ctx.r4.u32 == vo_object && !std::strcmp(e, "Pause_start")) {
      vo_object = 0;
      if (std::chrono::steady_clock::now() - vo_at < std::chrono::milliseconds(500)) {
        REXLOG_INFO("[svr2011] entrance music: the pause right after the music with a vocal is not passed on");
        ctx.r3.u64 = 0x7E000002u;  // (a playing id: not 0)
        return;
      }
    }
    // Test aid SVR2011_TEST_MUSIC_LOG=1 (tests are muted): each music / entrance sound event by name, with the
    // match frame - a mod's theme at a Royal Rumble entry (2.2.1 report 6dcc92: a mid-match entrant posts Play_MUS_<its
    // entrance music, 4 digits>; a USER PLAYLIST one (254) calls XMPPlayUserPlaylist instead - "user music: playing")
    if (static const bool music_log = std::getenv("SVR2011_TEST_MUSIC_LOG") != nullptr;
        music_log && (std::strstr(e, "MUS") || std::strstr(e, "Mus") || std::strstr(e, "Theme") || std::strstr(e, "Entr") ||
                      std::strstr(e, "Pause")))
      REXLOG_INFO("[svr2011] music event: {:.60} (object {:08X}, frame {})", e, ctx.r4.u32, Rd32(base + 0x82E3CD0C));
    // Test aid SVR2011_TEST_SOUND_LOG=1 (tests are muted): every sound event by name in a match, with the object, the
    // match frame and the caller - which hit, table and ladder sounds a match type plays (reports 63da60 / 2b8cc7).
    // Chants, crowd and commentary left out; at most 4000 lines.
    if (static const bool sound_log = std::getenv("SVR2011_TEST_SOUND_LOG") != nullptr; sound_log) {
      static int lines = 0;
      if (const uint32_t frame = Rd32(base + 0x82E3CD0C); frame && lines < 4000 && !std::strstr(e, "Crowd") &&
                                                          !std::strstr(e, "Chant") && std::strncmp(e, "Play_RA_", 8)) {
        ++lines;
        REXLOG_INFO("[svr2011] sound event: {:.60} (object {:08X}, frame {}, from {:08X})", e, ctx.r4.u32, frame,
                    uint32_t(ctx.lr));
        logged = std::string(e, strnlen(e, 60));
      }
    }
    uint32_t id = 0;
    svr2011::MatchSoundsEvent(e);  // (match_sounds.h)
    svr2011::StoryMusicEvent(e);  // (story_music.h: a Story Designer scene's own song pauses with the game)
    if (svr2011::JukeboxEvent(base, e, ctx.r4.u32)) {  // (jukebox.h: every menu song off)
      ctx.r3.u64 = 0x7E000001u;  // (a playing id: not 0)
      return;
    }
    if (svr2011::WeaponSoundMuted(e)) {  // (a weapon mod's own sound has its place: weapon_sounds.h)
      ctx.r3.u64 = 0x7E000001u;  // (a playing id: not 0)
      return;
    }
    if (svr2011::HctpDropsSound(base, e, ctx.r4.u32)) {  // (an HCTP room has its own ambience: hctp/audio.cpp)
      ctx.r3.u64 = 0x7E000001u;  // (a playing id: not 0)
      return;
    }
    if (svr2011::MediaEvent(base, e, ctx.r4.u32, &id)) {  // (a media mod's sound instead: media_mods.h)
      ctx.r3.u64 = id;
      return;
    }
    if (!std::strncmp(e, "Play_", 5)) {
      if (NameCallLog()) REXLOG_INFO("[svr2011] name call: event {:.60}", e);
      if (!std::strncmp(e, "Play_RA_", 8))
        if (const char* mod = std::strstr(e, "_MOD_"))
          if (const Mod* m = ModOf(uint32_t(std::atoi(mod + 5))); m && !m->voice.empty()) {
            // The game's own calls play 7 dB down: RA.pck's one actor-mixer (1AB691A1), every RA sound's parent,
            // has a volume of -7.0. A mod's call (its own player, at the file's level) the same, then call_gain=.
            constexpr float kGameCalls = -7.0f;
            REXLOG_INFO("[svr2011] superstar mods: {}: name call {} at {:.1f} dB (the game's calls' {:.0f}{})", m->name,
                        m->voice.filename().string(), kGameCalls + m->call_gain, kGameCalls,
                        m->call_gain ? fmt::format(", call_gain {:+.1f}", m->call_gain) : std::string());
            svr2011::PlayClip(m->voice, kGameCalls + m->call_gain);
          }
    }
  }
  const bool log_ra = NameCallLog() && ctx.r3.u32 >= 0x10000 &&
                      !std::strncmp(reinterpret_cast<const char*>(base + ctx.r3.u32), "Play_RA_", 8);
  std::string ev = log_ra ? std::string(reinterpret_cast<const char*>(base + ctx.r3.u32), 0, 60) : "";
  __imp__sub_82BEC030(ctx, base);
  if (log_ra) REXLOG_INFO("[svr2011] name call: {} -> playing id {}", ev, ctx.r3.u32);
  if (!logged.empty() && !ctx.r3.u32) REXLOG_INFO("[svr2011] sound event: {} - NOT PLAYED (the game has no such event loaded)", logged);
}
REX_EXTERN(__imp__sub_825FDCD8);
REX_HOOK_RAW(sub_825FDCD8) {
  if (const Mod* m = ModOfCommentary(ctx.r3.u32)) {
    if (m->call >= 0) {  // (a nickname: the CAS_* banks all have commentary)
      ctx.r3.u64 = 1;
      return;
    }
    ctx.r3.u64 = m->base;  // (as the base would be)
  }
  __imp__sub_825FDCD8(ctx, base);
}

// ---- Attires
// How many attires a character has, and each one's name and unlock, come from
// misc.pac's COS table (BATS/INIT entry 5, by character id; 80 records, most
// taken): the mods aren't in it, so the select screen offered no CHANGE
// ATTIRE. Its lookups answer for them instead: sub_828C4140(mgr, id, mode)
// the count, sub_828C4060(mgr, id, attire) the {name string id, unlock}
// pair (unlock -1: always; sub_828C2240's "available" reads it).
REX_EXTERN(__imp__sub_828C4140);
REX_HOOK_RAW(sub_828C4140) {
  if (const Mod* m = ModOf(ctx.r4.u32); m && m->attires > 1 && m->attire_pairs) {
    ctx.r3.u64 = m->attires;
    return;
  }
  const uint32_t id = ctx.r4.u32, mode = ctx.r5.u32;
  __imp__sub_828C4140(ctx, base);
  const uint32_t game = ctx.r3.u32;
  if (g_attire_pairs.count(id)) {  // (attire mods: up to the last attire one of them gives)
    uint32_t n = ctx.r3.u32;
    for (const auto& a : g_attire_mods)
      if (a.id == id) n = std::max(n, a.attire + 1);
    ctx.r3.u64 = std::min(n, 4u);
  }
  static const bool log = std::getenv("SVR2011_TEST_ATTIRE_LOG") != nullptr;  // (test aid: the count asked for)
  if (log)
    REXLOG_INFO("[svr2011] attire count: id {} mode {} -> {} (the game's {}, lr {:08X})", id, mode, ctx.r3.u32, game,
                uint32_t(ctx.lr));
}
REX_EXTERN(__imp__sub_828C4060);
REX_HOOK_RAW(sub_828C4060) {
  if (const Mod* m = ModOf(ctx.r4.u32); m && m->attires > 1 && m->attire_pairs) {
    ctx.r3.u64 = ctx.r5.u32 < m->attires ? m->attire_pairs + ctx.r5.u32 * 8 : 0;
    return;
  }
  const uint32_t id = ctx.r4.u32, attire = ctx.r5.u32;
  const auto it = g_attire_pairs.find(id);
  if (it != g_attire_pairs.end() && attire < 4 && AttireModOf(id, attire)) {
    ctx.r3.u64 = it->second + attire * 8;
    return;
  }
  __imp__sub_828C4060(ctx, base);
  // (a superstar the table has no record for - the DLC superstars 51-58: the count's 0 - with attire mods: the
  // others are ORIGINAL ATTIRE, always available, as the port's table has them - else the select screen counted
  // only the mods' attires as available and offered no CHANGE ATTIRE)
  if (!ctx.r3.u32 && it != g_attire_pairs.end() && attire < 4) ctx.r3.u64 = it->second + attire * 8;
  static const bool log = std::getenv("SVR2011_TEST_ATTIRE_LOG") != nullptr;
  if (log) REXLOG_INFO("[svr2011] attire pair: id {} attire {} -> {:08X}", id, attire, ctx.r3.u32);
}

// Superstar Threads' attire menu (sub_8279D500) goes by the same table through lookups of its own: sub_828C3FF8(mgr,
// id, attire) - does the superstar have that attire (the first always) - and sub_828C3F70(mgr, id, attire), its name's
// string id. A mod isn't in the table, so every attire but its first was locked, without a name (report e37bc6: parts
// made for a second or third attire couldn't be reached). An attire without Threads parts stays locked.
REX_EXTERN(__imp__sub_828C3FF8);
REX_HOOK_RAW(sub_828C3FF8) {
  const uint32_t attire = ctx.r5.u32, lr = uint32_t(ctx.lr);
  // (the menu's two calls: 0x8279CF5C can it be picked, 0x8279D6A4 does it get a name)
  if (lr == 0x8279CF5C || lr == 0x8279D6A4)
    if (const Mod* m = ModOf(ctx.r4.u32); m && attire) {
      ctx.r3.u64 = attire < m->attires && (lr != 0x8279CF5C || svr2011::ThreadsAttireParts(base, attire));
      return;
    }
  __imp__sub_828C3FF8(ctx, base);
}
REX_EXTERN(__imp__sub_828C3F70);
REX_HOOK_RAW(sub_828C3F70) {
  if (const Mod* m = ModOf(ctx.r4.u32)) {
    const uint32_t attire = ctx.r5.u32;
    ctx.r3.u64 = m->attire_pairs && attire < m->attires ? Rd32(base + m->attire_pairs + attire * 8) : 9;  // (9: ORIGINAL ATTIRE)
    return;
  }
  __imp__sub_828C3F70(ctx, base);
}

// ---- The select screen's model framing
// Where the panel's 3D model stands comes from a placement table by character
// id (DLC_HD/SD.pac MMDL/BIND "MMPS": per layout {id, dx, dy, dz}; scratchpad
// re_framing). Ids not in it get no offsets: a mod stood too high, its head
// cut off at the top. sub_8273D1D0(mgr, slot, layout, out) looks the slot's
// id up (slot = mgr + slot * 116: the id at +64 when +20 == 1, else +44): for
// a mod, its base's. An id the table doesn't have (the managers - Stephanie,
// Teddy Long, Paul Bearer, Tiffany, The Hurricane, Hornswoggle - floated in
// the EXTRA list; a mod whose base is one of them too) takes the entry of a
// listed character of the same gender and the nearest height (record +28).
uint32_t FramingStandIn(uint8_t* base, uint32_t mgr, uint32_t layout, uint32_t id) {
  const auto rec = [&](uint32_t i) -> const uint8_t* {
    const uint32_t si = i < 512 ? svr2011::RosterIndex(base, i) : 0xFFFF;
    return si < 512 ? base + svr2011::RosterEntry(kRecords, kRecordSize, si) : nullptr;
  };
  const uint8_t* r = rec(id);
  if (!r) return 0;
  const uint32_t count = Rd32(base + mgr + 788 + 44 * layout);
  const uint32_t entries = Rd32(base + mgr + 792 + 44 * layout);
  if (!entries || count > 1024) return 0;
  uint32_t best = 0, best_d = ~0u;
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t c = Rd32(base + entries + i * 16);
    const uint8_t* cr = c >= 100 ? rec(c) : nullptr;  // (disc superstars; 50-69 are DLC/placeholders)
    if (!cr || cr[208] != r[208]) continue;
    const uint32_t d = uint32_t(std::abs(int(Rd16(cr + 28)) - int(Rd16(r + 28))));
    if (d < best_d) best = c, best_d = d;
  }
  return best;
}
REX_EXTERN(__imp__sub_8273D1D0);
REX_HOOK_RAW(sub_8273D1D0) {
  const uint32_t mgr = ctx.r3.u32, slot = mgr + ctx.r4.u32 * 116, layout = ctx.r5.u32;
  const uint32_t field = slot + (Rd32(base + slot + 20) == 1 ? 64 : 44);
  const uint32_t id = Rd32(base + field);
  const Mod* m = ModOf(id);
  const uint32_t look = m ? m->base : id;
  const uint64_t r4 = ctx.r4.u64, r5 = ctx.r5.u64, r6 = ctx.r6.u64;
  Wr32(base + field, look);
  __imp__sub_8273D1D0(ctx, base);
  if (ctx.r3.u32 == 0 && look >= 50 && layout < 14) {
    if (const uint32_t s = FramingStandIn(base, mgr, layout, look)) {
      static std::set<uint32_t> told;
      if (told.insert(look).second) REXLOG_INFO("[svr2011] select framing: id {} uses {}'s", look, s);
      ctx.r3.u64 = mgr, ctx.r4.u64 = r4, ctx.r5.u64 = r5, ctx.r6.u64 = r6;
      Wr32(base + field, s);
      __imp__sub_8273D1D0(ctx, base);
    }
  }
  Wr32(base + field, id);
}

// ---- The select / VS screen pose
// sub_8273D4A0(mgr, slot) gives the motion the panel's model plays: the
// slot's id (as for the framing above) looked up in {id, motion} pairs
// (mgr+1392, count mgr+1380; motion -1 = none); not found, the next motion of
// a rotating list (mgr+1388 / +1376 when sub_828B6950() == 1, else mgr+1384 /
// +1372); no lists, 32500. A mod isn't in the pairs, so it took a rotating
// pose: now its base's, or the manifest's pose= (a superstar id: that
// superstar's pose; else a motion id itself).
uint32_t PoseOf(uint8_t* base, uint32_t mgr, uint32_t id) {
  const uint32_t pairs = Rd32(base + mgr + 1392), count = Rd32(base + mgr + 1380);
  if (!pairs || count > 4096) return 0;
  for (uint32_t i = 0; i < count; ++i)
    if (Rd32(base + pairs + i * 8) == id && Rd32(base + pairs + i * 8 + 4) != 0xFFFFFFFFu)
      return Rd32(base + pairs + i * 8 + 4);
  return 0;
}
// ---- A Created Superstar's Menu Screen Pose (report 123925)
// The editor's page keeps one byte per attire in the .cas and previews it with motion 1010, x = pose * 2 (+ 1 for a
// diva: the bank has 18 poses, the odd x only for the first 9), from pac\edit\edit.pac's EDIT/MOT. The game reads the
// byte nowhere else: a CAW on the select screen isn't in the pairs above and takes a rotating pose. Now, when a CAW has
// a pose set, the select screen also loads EDIT/MOT (its own loader, as the MMDL/MOTN one) and that CAW's panel plays
// it. Byte 0 is the first pose and also "never set": those keep the rotating poses.
constexpr uint32_t kCawBlocks = 0xB6364, kCawBlock = 0x24818, kCawPoseByte = 0x24814;
constexpr uint32_t kCawPoseMotion = 1010;
uint32_t g_pose_bank = 0;                               // (guest: the loader of EDIT/MOT, while it's loaded)
int g_panel_pose_x[6] = {-1, -1, -1, -1, -1, -1};       // (per panel: the x of its pose)
std::chrono::steady_clock::time_point g_pose_started[6];  // (per panel: its pose's last start - kPoseLoop)
constexpr auto kPoseLoop = std::chrono::milliseconds(2500);

int CawPose(uint32_t id, uint32_t attire) {
  if (id >= 50 || attire >= 4 || g_save_file.empty()) return 0;
  // (test aid SVR2011_TEST_CAW_POSE=<id>=<pose>[,...]: that CAW's pose, whatever its file holds)
  static const std::string test = svr2011::Env("SVR2011_TEST_CAW_POSE");
  for (size_t at = 0; at < test.size();) {
    size_t end = test.find(',', at);
    if (end == std::string::npos) end = test.size();
    const std::string one = test.substr(at, end - at);
    if (const size_t eq = one.find('='); eq != std::string::npos && uint32_t(std::atoi(one.c_str())) == id)
      return std::atoi(one.c_str() + eq + 1);
    at = end + 1;
  }
  char name[32];
  std::snprintf(name, sizeof name, "%02uCreateSuperStar.cas", id);
  std::ifstream in(g_save_file.parent_path() / name, std::ios::binary);
  if (!in) return 0;
  in.seekg(kCawBlocks + attire * kCawBlock + kCawPoseByte);
  char pose = 0;
  if (!in.get(pose)) return 0;
  return uint8_t(pose) < 18 ? uint8_t(pose) : 0;
}

bool AnyCawPose() {
  for (uint32_t id = 0; id < 50; ++id)
    for (uint32_t attire = 0; attire < 4; ++attire)
      if (CawPose(id, attire)) return true;
  return false;
}

void FreePoseBank(PPCContext& ctx, uint8_t* base) {
  if (!g_pose_bank) return;
  const uint32_t loader = g_pose_bank;
  g_pose_bank = 0;
  const auto saved = ctx;
  ctx.r1.u64 = saved.r1.u32 - 0x200;
  ctx.r3.u64 = loader;
  sub_8274D0D8(ctx, base);
  ctx.r3.u64 = loader, ctx.r4.u64 = 1;
  sub_8269B2D0(ctx, base);
  ctx = saved;
  REXLOG_INFO("[svr2011] select pose: EDIT/MOT freed");
}

// (as sub_8273F5C0 asks for MMDL/MOTN, in the select screen's heap)
void LoadPoseBank(PPCContext& ctx, uint8_t* base, uint32_t mgr) {
  const auto saved = ctx;
  const uint32_t sp = saved.r1.u32 - 0x300, name = sp + 96, args = sp + 128;
  ctx.r1.u64 = sp;
  sub_8269A478(ctx, base);
  const uint32_t was = ctx.r3.u32;
  ctx.r3.u64 = Rd32(base + mgr + 712);
  sub_8269AC60(ctx, base);
  ctx.r3.u64 = 80;
  sub_82150000(ctx, base);
  if (const uint32_t loader = ctx.r3.u32) {
    ctx.r3.u64 = loader;
    sub_8274D098(ctx, base);
    std::memset(base + name, 0, 20);
    std::memcpy(base + name, "/EDIT/MOT", 9);
    ctx.r3.u64 = args;
    sub_8273E9A0(ctx, base);
    ctx.r3.u64 = args, ctx.r4.u64 = 32, ctx.r5.u64 = name, ctx.r6.u64 = 20;
    sub_826A0468(ctx, base);
    sub_825743A8(ctx, base);
    Wr32(base + args + 32, ctx.r3.u32);
    Wr32(base + args + 36, 1);
    Wr32(base + args + 40, 0);
    Wr32(base + args + 44, 0);
    Wr32(base + args + 48, 1);
    Wr32(base + args + 52, 0);
    Wr32(base + args + 56, 0);
    Wr32(base + args + 60, 99);
    ctx.r3.u64 = loader, ctx.r4.u64 = args;
    sub_8274D7A0(ctx, base);
    g_pose_bank = loader;
    REXLOG_INFO("[svr2011] select pose: a Created Superstar has a Menu Screen Pose - EDIT/MOT loaded");
  }
  ctx.r3.u64 = was;
  sub_8269AC60(ctx, base);
  ctx = saved;
}

REX_EXTERN(__imp__sub_8273F5C0);
REX_HOOK_RAW(sub_8273F5C0) {
  const uint32_t mgr = ctx.r3.u32, before = Rd32(base + mgr + 728);
  __imp__sub_8273F5C0(ctx, base);
  if (Rd32(base + mgr + 728) == before) return;  // (the screen's load didn't start on this call)
  const auto r3 = ctx.r3.u64;
  FreePoseBank(ctx, base);
  if (AnyCawPose()) LoadPoseBank(ctx, base, mgr);
  ctx.r3.u64 = r3;
}
REX_EXTERN(__imp__sub_8273D758);
REX_HOOK_RAW(sub_8273D758) {
  FreePoseBank(ctx, base);
  std::fill(std::begin(g_panel_pose_x), std::end(g_panel_pose_x), -1);
  __imp__sub_8273D758(ctx, base);
}
// A panel's motion starts here (r5 motion, r6 x); a pose put off to later is in the panel's +120 for sub_8273DF80.
REX_EXTERN(__imp__sub_8273D978);
REX_HOOK_RAW(sub_8273D978) {
  const uint32_t panel = ctx.r4.u32;
  const bool pose = ctx.r5.u32 == kCawPoseMotion && panel < 6 && g_panel_pose_x[panel] >= 0;
  if (pose) ctx.r6.u64 = uint32_t(g_panel_pose_x[panel]);
  __imp__sub_8273D978(ctx, base);
  if (pose && ctx.r3.u32 == 1) g_pose_started[panel] = std::chrono::steady_clock::now();  // (it started: kPoseLoop)
}
// A CAW's pose loops (report 2b7c0d, 2.2.4: EDIT/MOT's poses play once and hold their last frame - the game's own
// select motions loop by themselves, and a held pose read as "static"). sub_8273F9A0(mgr) runs every frame on the
// select screen: a panel playing its pose kPoseLoop after its last start gets it again (sub_8273D978, as the game
// asks a panel's motion; the hook above sets the pose's x and notes the start).
// Report b0ee60 (2.2.5): the loop above restarts fine (also in the CAW list), but an EDIT/MOT pose is a still pose -
// it plays its way in and holds, so starting it again looks the same: the CAW stayed a static render on the grid
// (the VS screen animates it with the game's own motion). Now the pose plays once, then after kPoseLoop the panel
// gets the motion the game would give it (sub_8273D4A0's own pick: a rotating select motion, which loops by itself).
// A new pick on that panel (the cursor moves, another CAW) plays the pose again.
bool g_panel_idle[6] = {}, g_panel_ready[6] = {};
REX_EXTERN(__imp__sub_8273D4A0);
REX_EXTERN(__imp__sub_8273F9A0);
REX_HOOK_RAW(sub_8273F9A0) {
  const uint32_t mgr = ctx.r3.u32;
  __imp__sub_8273F9A0(ctx, base);
  if (!g_pose_bank) return;
  static const bool log = std::getenv("SVR2011_TEST_POSE_LOG") != nullptr;
  static const bool old = std::getenv("SVR2011_TEST_POSE_HOLD_OLD") != nullptr;  // (test aid: 2.2.5's restart)
  const auto now = std::chrono::steady_clock::now();
  for (uint32_t panel = 0; panel < 6; ++panel) {
    if (g_panel_pose_x[panel] < 0 || g_panel_idle[panel]) continue;
    // (a panel plays motions only at state 4 or 5: its pose shows from then on, so kPoseLoop counts from then)
    const uint32_t slot = mgr + panel * 116, state = Rd32(base + slot + 16);
    if (state != 4 && state != 5) {
      g_panel_ready[panel] = false;
      continue;
    }
    if (!g_panel_ready[panel]) g_panel_ready[panel] = true, g_pose_started[panel] = now;
    if (now - g_pose_started[panel] < kPoseLoop) continue;
    g_pose_started[panel] = now;  // (tried: not again before kPoseLoop, started or not)
    const auto saved = ctx;
    ctx.r1.u64 = saved.r1.u32 - 0x100;
    uint32_t motion = kCawPoseMotion, x = uint32_t(g_panel_pose_x[panel]);
    if (!old) {
      ctx.r3.u64 = mgr, ctx.r4.u64 = panel;
      __imp__sub_8273D4A0(ctx, base);  // (the game's own pick for this panel, not the pose)
      motion = ctx.r3.u32, x = 0;
    }
    ctx.r3.u64 = mgr, ctx.r4.u64 = panel, ctx.r5.u64 = motion, ctx.r6.u64 = x;
    ctx.r7.u64 = 0, ctx.r8.u64 = 0;
    sub_8273D978(ctx, base);
    const uint32_t started = ctx.r3.u32;
    ctx = saved;
    if (started && !old) g_panel_idle[panel] = true;
    if (log)
      REXLOG_INFO("[svr2011] select pose: panel {} state {} list {} -> {} {}", panel, state,
                  Rd32(base + slot + 20), motion, started ? "started" : "not started");
  }
}
// (r3 the screen, r4 the panel) A panel's first motion starts here, with x 0 or the +120 sub_8273D978 put off: while it
// runs, motion 1010 is that panel's pose - in the check that it's there and in the start.
int g_starting_pose_x = -1;
REX_EXTERN(__imp__sub_8238C808);
REX_HOOK_RAW(sub_8238C808) {
  if (g_starting_pose_x >= 0 && ctx.r4.u32 == kCawPoseMotion) ctx.r5.u64 = uint32_t(g_starting_pose_x);
  __imp__sub_8238C808(ctx, base);
}
#ifdef SVR2011_DEBUG_SUITE
// Test aid, debug suite only: SVR2011_TEST_WEAPON_MOTION_TRACE=1 - every weapon motion (ids 14000-15999, and the idle 20400) the setter
// sub_82396E80(object, id, x, y) is asked for: the key, what it is set on (a person of the match or one of the 72
// weapon objects at 0x82DE0220), the object's +96 (a weapon's holder as sub_8218FDD0 writes it), the weapon the
// person holds (+1828: slot, its model +80 and its type +1156 - the x a weapon's motions go by), the caller and the
// match frame. For: who asks for the victim's key of a two-person weapon motion (15111 ...), and with whose x.
// At most 600 lines a run, and 200 more for the idle. Reads only.
void TraceWeaponMotion(const PPCContext& ctx, uint8_t* base) {
  static const bool on = std::getenv("SVR2011_TEST_WEAPON_MOTION_TRACE") != nullptr;
  const uint32_t id = ctx.r4.u32 & 0xFFFF;
  const bool idle = id == 20400;  // the idle a person stands in, also with a weapon in his hand
  if (!on || (!idle && (id < 14000 || id >= 16000))) return;
  static std::atomic<int> lines{0}, idle_lines{0};  // the idle has its own count: it must not use up the others
  if ((idle ? idle_lines : lines).fetch_add(1) >= (idle ? 200 : 600)) return;
  constexpr uint32_t kPeople = 0x82E3CC50, kWeapons = 0x82DE0220;
  const uint32_t obj = ctx.r3.u32;
  const auto ok = [](uint32_t p) { return p >= 0x40000000u && !(p & 3); };
  int person = -1, slot = -1;
  for (uint32_t i = 0; i < 10 && person < 0; ++i)
    if (Rd32(base + kPeople + i * 4) == obj) person = ok(obj) ? int(Rd32(base + obj + 1156)) : -1;
  for (uint32_t i = 0; i < 72 && slot < 0; ++i)
    if (Rd32(base + kWeapons + i * 4) == obj) slot = int(i);
  std::string what = person >= 0 ? fmt::format("person {}", person)
                     : slot >= 0 ? fmt::format("weapon slot {}", slot)
                                 : fmt::format("object {:08X}", obj);
  std::string held = "-";
  if (ok(obj)) {
    if (slot >= 0) {
      what += fmt::format(" (model {}, type {})", Rd32(base + obj + 80), Rd32(base + obj + 1156));
    } else if (const uint32_t h = Rd32(base + obj + 1828); h < 72) {
      const uint32_t w = Rd32(base + kWeapons + h * 4);
      held = ok(w) ? fmt::format("slot {} model {} type {}", h, Rd32(base + w + 80), Rd32(base + w + 1156))
                   : fmt::format("slot {} (empty)", h);
    }
  }
  REXLOG_INFO("[svr2011] weapon motion: id {} x {} y {} on {} | +96 {:08X} | holds {} | motion x now {} | caller "
              "{:08X} | frame {}",
              id, ctx.r5.u32 & 0xFF, ctx.r6.u32 & 0xFF, what, ok(obj) ? Rd32(base + obj + 96) : 0, held,
              ok(obj) ? Rd32(base + obj + 216) : 0, uint32_t(ctx.lr), Rd32(base + 0x82E3CD0C));
}
#endif
REX_EXTERN(__imp__sub_82396E80);
REX_HOOK_RAW(sub_82396E80) {
  if (g_starting_pose_x >= 0 && ctx.r4.u32 == kCawPoseMotion) ctx.r5.u64 = uint32_t(g_starting_pose_x);
#ifdef SVR2011_DEBUG_SUITE
  TraceWeaponMotion(ctx, base);
#endif
  // (a man's strike with a weapon in his hands, sub_82297D40, and the 15250 of any place: by HCTP's rules with a weapon of an HCTP room's own)
  if (ctx.r4.u32 == 15250 || (ctx.r4.u32 == 15120 && uint32_t(ctx.lr) >= 0x82297D40 && uint32_t(ctx.lr) < 0x82298740)) {
    const uint32_t man = ctx.r3.u32, was = ctx.r4.u32, act = svr2011::HctpArmedStrike(base, man, was);
    if (!act) return;  // (an HCTP room's extinguisher: no strike)
    ctx.r4.u64 = act;
    __imp__sub_82396E80(ctx, base);
    if (act != was) base[man + 2176] = uint8_t(act >> 8), base[man + 2177] = uint8_t(act);  // (as the game does after a 15250)
    return;
  }
  __imp__sub_82396E80(ctx, base);
}
REX_EXTERN(__imp__sub_8273DF80);
REX_HOOK_RAW(sub_8273DF80) {
  g_starting_pose_x = ctx.r4.u32 < 6 ? g_panel_pose_x[ctx.r4.u32] : -1;
  if (g_starting_pose_x >= 0) g_pose_started[ctx.r4.u32] = std::chrono::steady_clock::now();
  __imp__sub_8273DF80(ctx, base);
  g_starting_pose_x = -1;
}

REX_HOOK_RAW(sub_8273D4A0) {
  const uint32_t mgr = ctx.r3.u32, slot = mgr + ctx.r4.u32 * 116;
  const uint32_t id = Rd32(base + slot + (Rd32(base + slot + 20) == 1 ? 64 : 44));
  static bool listed = false;
  if (!listed && std::getenv("SVR2011_TEST_POSE_LOG")) {
    listed = true;
    const uint32_t pairs = Rd32(base + mgr + 1392), count = Rd32(base + mgr + 1380);
    std::string t;
    for (uint32_t i = 0; pairs && i < count && i < 4096; ++i)
      t += fmt::format(" {}:{}", Rd32(base + pairs + i * 8), int32_t(Rd32(base + pairs + i * 8 + 4)));
    REXLOG_INFO("[svr2011] select pose: {} pairs:{}", count, t);
    for (int k = 0; k < 2; ++k) {
      const uint32_t list = Rd32(base + mgr + (k ? 1388 : 1384)), n = Rd32(base + mgr + (k ? 1376 : 1372));
      std::string u;
      for (uint32_t i = 0; list && i < n && i < 256; ++i) u += fmt::format(" {}", Rd32(base + list + i * 4));
      REXLOG_INFO("[svr2011] select pose: rotating list {} ({}):{}", k, n, u);
    }
  }
  // (test aid SVR2011_TEST_POSE_AS=<id>=<mod id>: that superstar's panel
  // takes the mod's pose - the select cursor starts on a disc superstar)
  uint32_t as = id;
  if (const char* v = std::getenv("SVR2011_TEST_POSE_AS"); v && uint32_t(std::atoi(v)) == id)
    if (const char* q = std::strchr(v, '=')) as = uint32_t(std::atoi(q + 1));
  // (a Created Superstar with a pose set, once its bank has a slot; else as any CAW)
  if (ctx.r4.u32 < 6) g_panel_pose_x[ctx.r4.u32] = -1, g_panel_idle[ctx.r4.u32] = g_panel_ready[ctx.r4.u32] = false;
  // (test aid SVR2011_TEST_POSE_ALL=<pose>: every panel plays that Menu Screen Pose, as a Created Superstar's - the
  // select cursor starts on a disc superstar: A on it picks him, this asks; with SVR2011_TEST_CAW_POSE set, so the
  // screen loads EDIT/MOT)
  static const int pose_all = [] { const char* v = std::getenv("SVR2011_TEST_POSE_ALL"); return v ? std::atoi(v) : 0; }();
  if ((id < 50 || pose_all) && ctx.r4.u32 < 6 && g_pose_bank && Rd32(base + g_pose_bank + 44) != 0xFFFFFFFFu) {
    const uint32_t which = Rd32(base + slot + 20) == 1 ? 64 : 44;
    if (const int pose = pose_all ? pose_all : CawPose(id, Rd32(base + slot + which + 4))) {
      const uint32_t panel = ctx.r4.u32;
      const auto saved = ctx;
      ctx.r1.u64 = saved.r1.u32 - 0x100;
      ctx.r3.u64 = id;
      sub_828B6950(ctx, base);
      const bool diva = ctx.r3.u32 == 1;
      ctx = saved;
      g_panel_pose_x[panel] = pose * 2 + (diva && pose < 9 ? 1 : 0);
      static std::set<uint32_t> told_caw;
      if (told_caw.insert(id << 8 | uint32_t(pose)).second)
        REXLOG_INFO("[svr2011] select pose: Created Superstar {} attire {} plays its Menu Screen Pose {} (x {})", id,
                    Rd32(base + slot + which + 4), pose, g_panel_pose_x[panel]);
      ctx.r3.u64 = kCawPoseMotion;
      return;
    }
  }
  const Mod* m = ModOf(as);
  uint32_t motion = 0;
  if (m) motion = m->pose >= 512 ? m->pose : PoseOf(base, mgr, m->pose ? m->pose : m->base);
  if (!motion) {
    __imp__sub_8273D4A0(ctx, base);
    if (std::getenv("SVR2011_TEST_POSE_LOG")) REXLOG_INFO("[svr2011] select pose: id {} -> {}", id, ctx.r3.u32);
    return;
  }
  static std::set<uint32_t> told;
  if (told.insert(id << 16 ^ motion).second)
    REXLOG_INFO("[svr2011] select pose: mod id {} plays {}", as, motion);
  ctx.r3.u64 = motion;
}

// The file system's pacs registered (from the ARC / from each pac's header).
REX_EXTERN(__imp__sub_825953B0);
REX_HOOK_RAW(sub_825953B0) {
  __imp__sub_825953B0(ctx, base);
  const uint64_t r3 = ctx.r3.u64;
  Mount(ctx, base);
  ctx.r3.u64 = r3;
}
REX_EXTERN(__imp__sub_82595428);
REX_HOOK_RAW(sub_82595428) {
  // (a pac overlay - move packs: mount the pacs by reading each one's own
  // table - sub_825953B0, which mounts ours too - not the pre-built directory)
  if (!svr2011::PacListFolder().empty()) {
    REXLOG_INFO("[svr2011] pac list: mounting from the pacs' own tables");
    sub_825953B0(ctx, base);
    return;
  }
  __imp__sub_82595428(ctx, base);
  const uint64_t r3 = ctx.r3.u64;
  Mount(ctx, base);
  ctx.r3.u64 = r3;
}

// The roster records loaded (CHAR/DAT), the profiles (CHAR/PRO), a save loaded.
REX_EXTERN(__imp__sub_82B89E50);
REX_HOOK_RAW(sub_82B89E50) {
  Remember(base);
  __imp__sub_82B89E50(ctx, base);
  const auto r3 = ctx.r3.u64;
  RecordStubs(base);  // (per-mod saves: each mod slot as the game loads it, before ApplyRecords)
  // Test aid: SVR2011_TEST_SLOT_HELD=<mod id> - once the slot has a kept record
  // (a later load: a save), it gets what a save from before a mod swap brings:
  // another mod's record name and a stock superstar's profile (id 100's).
  // Logs whether that profile is still there after ApplyRecords.
  static const int held = std::getenv("SVR2011_TEST_SLOT_HELD") ? std::atoi(std::getenv("SVR2011_TEST_SLOT_HELD")) : -1;
  static bool held_done = false;
  uint8_t* held_sp = nullptr;
  svrfmt::Bytes held_profile;
  if (held >= 0 && !held_done) {
    const uint32_t si = svr2011::RosterIndex(base, uint32_t(held)), oi = svr2011::RosterIndex(base, 100);
    bool kept = false;
    for (const auto& k : g_kept) kept |= k.slot == uint32_t(held) && !k.record.empty();
    if (kept && si < 512 && oi < 512) {
      held_done = true;
      PutName(base + svr2011::RosterEntry(kRecords, kRecordSize, si), kFullName, "OLD MOD");
      held_sp = base + svr2011::RosterEntry(kProfiles, kProfileSize, si);
      std::memcpy(held_sp, base + svr2011::RosterEntry(kProfiles, kProfileSize, oi), kProfileSize);
      held_profile.assign(held_sp, held_sp + kProfileSize);
      REXLOG_INFO("[svr2011] superstar mods: test - id {} given \"OLD MOD\"'s record and id 100's profile", held);
    }
  }
  ApplyRecords(base);
  if (held_sp)
    REXLOG_INFO("[svr2011] superstar mods: test - id {} after the load: profile {}, name \"{}\"", held,
                std::memcmp(held_sp, held_profile.data(), kProfileSize) ? "its own" : "STILL THE OLD MOD'S",
                reinterpret_cast<const char*>(base + svr2011::RosterEntry(kRecords, kRecordSize, svr2011::RosterIndex(base, uint32_t(held))) + kFullName));
  ctx.r3.u64 = r3;
}
bool g_pro_load_ran = false;  // (sub_82594C78 ran inside sub_82B89DC0)
REX_EXTERN(__imp__sub_82594C78);
REX_HOOK_RAW(sub_82594C78) {
  g_pro_load_ran = true;
  Remember(base);
  std::vector<svrfmt::Bytes> before;  // (the mods' slots before the load: RecordBlanks)
  for (const auto& m : g_mods) {
    const uint32_t si = svr2011::RosterIndex(base, m.slot);
    before.push_back(si < 512 ? svrfmt::Bytes(base + svr2011::RosterEntry(kProfiles, kProfileSize, si),
                                              base + svr2011::RosterEntry(kProfiles, kProfileSize, si) + kProfileSize)
                              : svrfmt::Bytes());
  }
  __imp__sub_82594C78(ctx, base);
  const auto r3 = ctx.r3.u64;
  KeepBlankProfiles(base);
  RecordBlanks(base, before);
  KeepPoolPlaceholders(base);  // (the save cleaner's reference: before ApplyRecords sets the mods)
  ApplyRecords(base);
  // test aid: SVR2011_TEST_PRO_LOG=1 - each mod slot's entrance after the load
  // (music, movie, entrance number; a placeholder reads 255 255 4000)
  if (std::getenv("SVR2011_TEST_PRO_LOG"))
    for (const auto& m : g_mods) {
      const uint32_t si = svr2011::RosterIndex(base, m.slot);
      if (si >= 512) continue;
      const uint8_t* e = base + svr2011::RosterEntry(kProfiles, kProfileSize, si) + kEntrance;
      REXLOG_INFO("[svr2011] superstar mods: CHAR/PRO loaded: id {} music {} movie {} entrance {}", m.slot,
                  Rd16(e + kMusic), Rd16(e + kMovie), Rd16(e + 0x14));
    }
  ctx.r3.u64 = r3;
}
// The DLC manager's restore after a DLC scan (sub_8259CAA8, its backup made
// by sub_8259C9A8): writes the DLC ids' records and profiles back - for a
// mod on 59-69 the placeholder - after the port set them up. Same as after a
// CHAR/PRO load: the new placeholder version is recorded, the mod's put back.
REX_EXTERN(__imp__sub_8259CAA8);
REX_HOOK_RAW(sub_8259CAA8) {
  Remember(base);
  std::vector<svrfmt::Bytes> before;
  for (const auto& m : g_mods) {
    const uint32_t si = svr2011::RosterIndex(base, m.slot);
    before.push_back(si < 512 ? svrfmt::Bytes(base + svr2011::RosterEntry(kProfiles, kProfileSize, si),
                                              base + svr2011::RosterEntry(kProfiles, kProfileSize, si) + kProfileSize)
                              : svrfmt::Bytes());
  }
  __imp__sub_8259CAA8(ctx, base);
  const auto r3 = ctx.r3.u64;
  if (std::getenv("SVR2011_TEST_PRO_LOG")) REXLOG_INFO("[svr2011] superstar mods: DLC restore (sub_8259CAA8)");
  RecordBlanks(base, before);
  KeepPoolPlaceholders(base);
  ApplyRecords(base);
  ctx.r3.u64 = r3;
}
// The CHAR/PRO loader's callback (sub_82B89DC0). For a DLC's chEtc (DLC
// Vol03 at each DLC scan) it writes the DLC ids' profiles - placeholders for
// a mod on 59-69 - without reaching sub_82594C78: then, as after a CHAR/PRO
// load, the new placeholder version is recorded and the mods put back. (When
// sub_82594C78 ran, its hook did that.)
REX_EXTERN(__imp__sub_82B89DC0);
REX_HOOK_RAW(sub_82B89DC0) {
  std::vector<svrfmt::Bytes> before;
  for (const auto& m : g_mods) {
    const uint32_t si = svr2011::RosterIndex(base, m.slot);
    before.push_back(si < 512 ? svrfmt::Bytes(base + svr2011::RosterEntry(kProfiles, kProfileSize, si),
                                              base + svr2011::RosterEntry(kProfiles, kProfileSize, si) + kProfileSize)
                              : svrfmt::Bytes());
  }
  g_pro_load_ran = false;
  __imp__sub_82B89DC0(ctx, base);
  const auto r3 = ctx.r3.u64;
  if (!g_pro_load_ran) {
    if (std::getenv("SVR2011_TEST_PRO_LOG"))
      REXLOG_INFO("[svr2011] superstar mods: CHAR/PRO written without a load (a DLC's chEtc)");
    RecordBlanks(base, before);
    KeepPoolPlaceholders(base);
    ApplyRecords(base);
  }
  RedoHandovers(base, false);  // (a handed-over slot's saved profile, if the loader wrote it by now)
  ctx.r3.u64 = r3;
}
REX_EXTERN(__imp__sub_8259C9A8);
REX_HOOK_RAW(sub_8259C9A8) {
  if (std::getenv("SVR2011_TEST_PRO_LOG")) REXLOG_INFO("[svr2011] superstar mods: DLC backup (sub_8259C9A8)");
  __imp__sub_8259C9A8(ctx, base);
}
REX_EXTERN(__imp__sub_8257A218);
REX_HOOK_RAW(sub_8257A218) {
  g_save_loaded = true;  // (KeepPoolPlaceholders: the slots hold the save's data from here)
  svr2011::recomp_launcher::SaveLoaded();  // (RecompLauncher: unlocks right after a load aren't Ranked)
  __imp__sub_8257A218(ctx, base);
  const auto r3 = ctx.r3.u64;
  TempFromSave(base);  // (the fetched mods' ids as this save has them: from its image, before they're written)
  CheckSavedProfiles(base);  // (slots whose saved profile is another mod's: handed over by ApplyRecords)
  ApplyRecords(base);
  svr2011::PerModSavesLoaded(base);  // (key refs: the save's teams / titles / cards naming a mod)
  svr2011::UniverseModIdsLoaded(base);  // (per_mod_saves off: a mod away is nobody while playing - universe_ids.h)
  svr2011::HealCreatedFinishers(base);  // (slots naming a created finisher with no record: report 35cad9)
  svr2011::BigRosterTestCard(base);
  g_moves_checked = false;  // (the save's profiles - its kept edits - get CheckModProfiles' move check too)
  svr2011::UniverseModsLoaded(base);  // (the mods' Universe side table for this save)
  svr2011::ExtraUniverseLoaded(base);  // (Extra Universe Mode: back onto a custom show's day)
  svr2011::NewTitlesLoaded(base);  // (new titles' holders and cards: title_new.h)
  svr2011::NewTitlesTestCheck(ctx, base);
  ctx.r3.u64 = r3;
}

// WWE Universe's title holders (14 titles x 2 u16 ids at save + 0x7CD70) take mod ids as they are: a mod has its
// Universe entry (universe_mods.cpp), so a title it holds is booked like any other (47438dc kept mods off titles
// while they had none).

// Once a frame (the game's pad reads, frame_rate.cpp): a mod's profile that
// is a placeholder again gets the mod's back. A save's copy of a slot can be
// the placeholder (saved before the mod was installed): loading it put Jeff
// Hardy's back to it after the hooks above ran, and CREATE A MOVESET - no
// roster list (below) on the way - read the placeholder's finisher 15271, a
// move that doesn't exist (crash, 2.0.3). A save's edited copy is no
// placeholder and stays.
namespace svr2011 {
// A mod slot's move-set as the CPU and the player use it: the u16 move ids below the entrance block. Usable: ones
// the game has a record with motions for (MoveUsable). A profile copied from a base that is a blank placeholder,
// or a save's broken copy, has few or none: the CPU (and the player) got stuck in matches (player report, 20 Oct).
struct MovesetCount {
  int set = 0, usable = 0;
};
MovesetCount CountMoves(const uint8_t* profile) {
  MovesetCount c;
  for (uint32_t off = 0; off + 1 < kEntrance; off += 2) {
    const uint16_t id = Rd16(profile + off);
    if (!id || id == 0xFFFF) continue;
    ++c.set;
    c.usable += svr2011::MoveUsable(id) == 1;
  }
  return c;
}
bool MovesetWorks(const MovesetCount& c) { return c.usable >= kMinUsableMoves; }

// Fail-safe: a mod slot whose move-set doesn't work gets a stock superstar's whole move-set (one of the mod's
// gender - record +208 - picked by the mod's folder name: the same one every run), then the mod's own usable
// moves on top - never a stuck match.
void EnsureMoveset(uint8_t* base, uint8_t* sp, const Mod& m) {
  const MovesetCount now = CountMoves(sp);
  if (MovesetWorks(now)) return;
  const uint32_t mi = svr2011::RosterIndex(base, m.slot);
  const int gender = mi < 512 ? base[svr2011::RosterEntry(kRecords, kRecordSize, mi) + 208] : -1;
  std::vector<uint32_t> donors;
  for (uint32_t id = 100; id <= 321; ++id) {
    if (ModOf(id) || std::find(std::begin(kPool), std::end(kPool), id) != std::end(kPool)) continue;
    const uint32_t i = svr2011::RosterIndex(base, id);
    if (i >= 512 || !base[svr2011::RosterEntry(kRecords, kRecordSize, i) + kFullName]) continue;
    if (gender >= 0 && base[svr2011::RosterEntry(kRecords, kRecordSize, i) + 208] != gender) continue;
    if (MovesetWorks(CountMoves(base + svr2011::RosterEntry(kProfiles, kProfileSize, i)))) donors.push_back(id);
  }
  if (donors.empty()) {
    REXLOG_WARN("[svr2011] superstar mods: {}: its move-set doesn't work ({} of {} moves usable) and no stock one "
                "was found to give it", m.folder, now.usable, now.set);
    return;
  }
  uint32_t h = 2166136261u;
  for (char c : m.folder) h = (h ^ uint8_t(c)) * 16777619u;
  const uint32_t donor = donors[h % donors.size()];
  const uint8_t* dp = base + svr2011::RosterEntry(kProfiles, kProfileSize, svr2011::RosterIndex(base, donor));
  std::memcpy(sp, dp, kEntrance);  // (the move block only: below the entrance)
  for (const auto& [off, id] : m.moves)
    if (off + 1u < kEntrance && svr2011::MoveUsable(id) == 1) sp[off] = uint8_t(id >> 8), sp[off + 1] = uint8_t(id);
  const MovesetCount after = CountMoves(sp);
  REXLOG_WARN("[svr2011] superstar mods: {}: its move-set didn't work ({} of {} moves usable) - superstar {}'s (gender {}) "
              "given instead, with the mod's own on top ({} usable now)", m.folder, now.usable, now.set, donor, gender, after.usable);
}

// The created entrances (CREATE AN ENTRANCE's ADVANCED CREATION) the profiles hold, for the Mod Maker's "Made in the
// game" (a mod's cae=): <game>\Mods\.cae\<id>.bin (the 284-byte block as the game holds it) and list.txt
// ("<id>\t<name>"). Only that folder is written - never a save or a DLC file; a file only when it changed.
void ExportCreatedEntrances(const uint8_t* base) {
  static uint32_t frames = 0;
  static std::string last;  // (what was written: the profiles' created entrances, compared in memory)
  if (++frames % 300) return;  // (every 5 s: a save loaded, an entrance made in the game)
  {
    const uint32_t ri = svr2011::RosterIndex(base, 100);  // (the profiles loaded)
    if (ri >= 512 || !CountMoves(base + svr2011::RosterEntry(kProfiles, kProfileSize, ri)).set) return;
  }
  std::string now;
  for (uint32_t id = 1; id < 512; ++id) {
    const uint32_t i = svr2011::RosterIndex(base, id);
    if (i < 512 && base[svr2011::RosterEntry(kProfiles, kProfileSize, i) + kEntrance + 0xC7])
      now.append(reinterpret_cast<const char*>(base + svr2011::RosterEntry(kProfiles, kProfileSize, i) + kEntrance), kCaeSize);
  }
  if (now == last) return;
  last = now;
  std::error_code ec;
  const fs::path dir = g_game / "Mods" / ".cae";
  std::string list;
  std::set<std::string> keep = {"list.txt"}, seen;  // (seen: name + block - a copy slot of the same superstar once)
  for (uint32_t id = 1; id < 512; ++id) {
    const uint32_t i = svr2011::RosterIndex(base, id);
    if (i >= 512 || !base[svr2011::RosterEntry(kRecords, kRecordSize, i) + kFullName]) continue;
    const uint8_t* e = base + svr2011::RosterEntry(kProfiles, kProfileSize, i) + kEntrance;
    if (!e[0xC7]) continue;
    bool real = true;  // (each scene's motion: 0, or 10000 + 1000 * scene + an entrance)
    int parts = 0;
    for (uint32_t p = 0; p < 5; ++p) {
      const int n = e[kCaeFrom + 34 * p + 14] << 8 | e[kCaeFrom + 34 * p + 15];
      if (n && (n < int(10000 + 1000 * p) || n >= int(11000 + 1000 * p))) real = false;
      parts += n != 0;
    }
    if (!real || !parts) continue;
    char name[kNameLen + 1] = {};
    std::memcpy(name, base + svr2011::RosterEntry(kRecords, kRecordSize, i) + kFullName, kNameLen);
    if (!seen.insert(std::string(name) + std::string(reinterpret_cast<const char*>(e), kCaeSize)).second) continue;
    const std::string file = std::to_string(id) + ".bin";
    keep.insert(file);
    list += std::to_string(id) + "\t" + name + "\n";
    std::vector<uint8_t> have;
    if (std::ifstream in(dir / file, std::ios::binary); in) have.assign(std::istreambuf_iterator<char>(in), {});
    if (have.size() == kCaeSize && !std::memcmp(have.data(), e, kCaeSize)) continue;
    fs::create_directories(dir, ec);
    std::ofstream(dir / file, std::ios::binary).write(reinterpret_cast<const char*>(e), kCaeSize);
  }
  std::string old;
  if (std::ifstream in(dir / "list.txt", std::ios::binary); in) old.assign(std::istreambuf_iterator<char>(in), {});
  if (old != list && (!list.empty() || fs::exists(dir, ec))) {
    fs::create_directories(dir, ec);
    std::ofstream(dir / "list.txt", std::ios::binary) << list;
    REXLOG_INFO("[svr2011] superstar mods: created entrances for the Mod Maker: {} in {}",
                std::count(list.begin(), list.end(), '\n'), dir.string());
  }
  for (const auto& f : fs::directory_iterator(dir, ec))  // (ones gone from the profiles)
    if (!keep.count(f.path().filename().string())) fs::remove(f.path(), ec);
}

// Test aid SVR2011_TEST_SAVE_DUMP=<dir>: every 10 s, the save image in memory (0x812C0 bytes from 0x82E407C0: block A
// then block B, as the writer writes them) to <dir>\save_<n>.bin when it changed, and the mods' ids to <dir>\ids.txt -
// diffing the dumps finds the save's fields that hold a mod's id (superstar_threads.cpp's save-time dumps share the
// folder).
void SaveDumpTick(uint8_t* base) {
  static const char* dir = std::getenv("SVR2011_TEST_SAVE_DUMP");
  if (!dir) return;
  static auto next = std::chrono::steady_clock::now();
  static uint64_t last = 0;
  static int n = 0;
  const auto now = std::chrono::steady_clock::now();
  if (now < next) return;
  next = now + std::chrono::seconds(10);
  constexpr uint32_t kImage = 0x82E407C0, kImageSize = 0x812C0;
  const uint8_t* p = base + kImage;
  uint64_t h = 1469598103934665603ull;
  for (uint32_t i = 0; i < kImageSize; ++i) h = (h ^ p[i]) * 1099511628211ull;
  if (h == last) return;
  last = h;
  const fs::path d(dir);
  std::error_code ec;
  fs::create_directories(d, ec);
  std::ofstream(d / ("save_" + std::to_string(n) + ".bin"), std::ios::binary)
      .write(reinterpret_cast<const char*>(p), kImageSize);
  std::string ids;
  {
    std::lock_guard lock(g_slots_mutex);
    for (const auto& m : g_mods) ids += m.folder + "\t" + std::to_string(m.slot) + "\t" + std::to_string(m.key) + "\n";
  }
  std::ofstream(d / "ids.txt", std::ios::binary) << ids;
  REXLOG_INFO("[svr2011] save dump: save_{}.bin", n);
  ++n;
}

void CheckModProfiles(uint8_t* base) {
  SaveDumpTick(base);
  ExportCreatedEntrances(base);
  {
    std::lock_guard lock(g_slots_mutex);
    RedoHandovers(base, true);  // (a slot handed over at a save load: the save's own write after it)
  }
  svr2011::PerModSavesTick(base);  // (key refs in the save's late-written part: the title holders)
  UniverseModsTick(base);  // (the game wrote its save: the mods' Universe side table beside it)
  MarksTick(base);  // (and which mod each slot's saved profile is: mod_profiles.txt)
  svr2011::StoryModsTick();  // (Story Designer's stories that name a mod: story_mods.cpp)
  UniverseTeamsTick(base);  // (Universe's teams and stables made / changed / dissolved: logged)
  ExtraUniverseTestTick(base);  // (test aid SVR2011_TEST_EXTRA_VIEW)
  UniverseLogTick(base);  // (test aid SVR2011_TEST_UNIVERSE_LOG: what Universe changes in the save image)
  svr2011::NewTitlesTick(base);  // (the title list's pages: title_new.cpp)
  UniverseWelcomeTick(base);  // (the Universe welcome accepted: kept as seen in the save file at once)
  std::lock_guard lock(g_slots_mutex);
  for (const auto& m : g_mods) {
    const uint32_t si = svr2011::RosterIndex(base, m.slot);
    if (si >= 512) continue;
    bool have_blank = false;
    for (const auto& b : g_blank) have_blank |= b.first == m.slot;
    const uint8_t* sp = base + svr2011::RosterEntry(kProfiles, kProfileSize, si);
    if (have_blank && IsBlank(m.slot, sp) && !HoldsSetUp(m.slot, sp)) {
      ApplyRecords(base);
      g_moves_checked = false;  // (the profiles were set up again: checked again)
      return;
    }
  }
  // Once the move records are loaded: a mod's own move the game has no usable
  // record for (SetOwnMoves may have run before they were) goes back to the
  // base's - only where the slot still holds the mod's id; an edit only when it
  // holds a move the game has no record for (then the mod's own).
  bool& checked = g_moves_checked;
  if (checked || MoveUsable(0) < 0) return;
  {  // (the profiles loaded: a stock superstar holds its moves - else later)
    const uint32_t ri = svr2011::RosterIndex(base, 100);  // (THE ROCK)
    if (ri >= 512 || !CountMoves(base + svr2011::RosterEntry(kProfiles, kProfileSize, ri)).set) return;
  }
  checked = true;
  if (const char* f = std::getenv("SVR2011_TEST_DUMP_ENTRANCES")) {  // (test aid: every profile's entrance block, hex)
    if (FILE* o = std::fopen(f, "wb")) {
      for (uint32_t id = 0; id < 512; ++id) {
        const uint32_t i = svr2011::RosterIndex(base, id);
        if (i >= 512) continue;
        const uint8_t* e = base + svr2011::RosterEntry(kProfiles, kProfileSize, i) + kEntrance;
        std::fprintf(o, "%u ", id);
        for (uint32_t k = 0; k < 284; ++k) std::fprintf(o, "%02x", e[k]);
        std::fputc('\n', o);
      }
      std::fclose(o);
      REXLOG_INFO("[svr2011] superstar mods: test: entrance blocks written to {}", f);
    }
  }
  for (const auto& m : g_mods) {
    const uint32_t si = svr2011::RosterIndex(base, m.slot), bi = svr2011::RosterIndex(base, m.base);
    if (si >= 512 || bi >= 512) continue;
    uint8_t* sp = base + svr2011::RosterEntry(kProfiles, kProfileSize, si);
    const uint8_t* bp = base + svr2011::RosterEntry(kProfiles, kProfileSize, bi);
    // test aid: SVR2011_TEST_SAVED_MOVE=<folder>,<0xOFF>,<id> - that mod's slot holds the id, as a save made with
    // an older version of the mod would (moves_port.py renumber: a save holding the old id)
    if (const char* t = std::getenv("SVR2011_TEST_SAVED_MOVE")) {  // (several: ';' between)
      std::istringstream all(t);
      for (std::string v; std::getline(all, v, ';');) {
        const size_t c1 = v.find(','), c2 = c1 == std::string::npos ? c1 : v.find(',', c1 + 1);
        if (c2 == std::string::npos || v.substr(0, c1) != m.folder) continue;
        const uint32_t off = uint32_t(std::strtoul(v.c_str() + c1 + 1, nullptr, 0));
        const uint16_t id = uint16_t(std::strtoul(v.c_str() + c2 + 1, nullptr, 0));
        if (off + 1u < kEntrance) {
          sp[off] = uint8_t(id >> 8), sp[off + 1] = uint8_t(id);
          REXLOG_INFO("[svr2011] superstar mods: test: {} slot 0x{:03X} holds {}", m.folder, off, id);
        }
      }
    }
    std::string fixed, repaired, moved;
    if (!m.renumbered.empty())  // (a save of the mod's older version: its old ids, in any slot - an edited move-set too)
      for (uint32_t off = 0; off + 1 < kEntrance; off += 2) {
        const uint16_t raw = Rd16(sp + off);
        const auto r = m.renumbered.find(uint16_t(raw & 0x7FFF));
        if (r == m.renumbered.end() || MoveUsable(r->second) != 1) continue;
        const uint16_t v = uint16_t((raw & 0x8000) | r->second);
        sp[off] = uint8_t(v >> 8), sp[off + 1] = uint8_t(v);
        moved += fmt::format(" 0x{:03X}={}->{}", off, r->first, r->second);
      }
    if (!moved.empty())
      REXLOG_WARN("[svr2011] superstar mods: {}: saved moves on the ids the mod had before (renumbered), its new ids put "
                  "in:{}", m.folder, moved);
    {  // (a save from before the mod's move got an id of its own: MovedSlot)
      std::string own;
      for (const auto& s : m.moved_slots) {
        if (s.off + 1u >= kEntrance) continue;
        const uint16_t raw = Rd16(sp + s.off);
        if ((raw & 0x7FFF) != s.from || MoveUsable(s.to) != 1) continue;
        const uint16_t v = uint16_t((raw & 0x8000) | s.to);
        sp[s.off] = uint8_t(v >> 8), sp[s.off + 1] = uint8_t(v);
        own += fmt::format(" 0x{:03X}={}->{}", s.off, s.from, s.to);
      }
      if (!own.empty())
        REXLOG_INFO("[svr2011] superstar mods: {}: saved moves on an id another pack shares, the mod's own move's id put "
                    "in:{}", m.folder, own);
    }
    for (const auto& [off, id] : m.moves) {
      if (off + 1u >= kEntrance) continue;
      const uint16_t cur = uint16_t(Rd16(sp + off) & 0x7FFF);
      if (cur == id) {
        if (MoveUsable(id) != 0) continue;
        sp[off] = bp[off], sp[off + 1] = bp[off + 1];
        fixed += fmt::format(" 0x{:03X}={}", off, id);
      } else if ((!cur || MoveUsable(cur) == 0) && MoveUsable(id) == 1) {
        // (a saved edit - or an older version of the mod - holding a move the game has no record for, or none:
        // the mod's own move. Sabu 1.5's finisher 6861 had no record - 1.7 moved it to 6027 - and a save whose
        // move-set was edited kept 6861: the finisher started and stopped after the flip.)
        sp[off] = uint8_t(id >> 8), sp[off + 1] = uint8_t(id);
        repaired += fmt::format(" 0x{:03X}={}->{}", off, cur, id);
      }
    }
    if (!fixed.empty())
      REXLOG_WARN("[svr2011] superstar mods: {}: moves the game doesn't have, the base's put back:{}", m.folder, fixed);
    if (!repaired.empty())
      REXLOG_WARN("[svr2011] superstar mods: {}: saved moves the game has no record for, the mod's own put back:{}",
                  m.folder, repaired);
    {  // (any slot - an edited move-set too - holding a move with no motion anywhere: the base's)
      std::string none;
      for (uint32_t off = 0; off + 1 < kEntrance; off += 2) {
        const uint16_t cur = uint16_t(Rd16(sp + off) & 0x7FFF);
        if (!cur || !svr2011::NoMotionMove(cur)) continue;
        sp[off] = bp[off], sp[off + 1] = bp[off + 1];
        none += fmt::format(" 0x{:03X}={}", off, cur);
      }
      if (!none.empty())
        REXLOG_WARN("[svr2011] superstar mods: {}: saved moves with no motion in the game or a pack (a removed or "
                    "renumbered pack's), the base's put in:{}", m.folder, none);
    }
    if (const char* t = std::getenv("SVR2011_TEST_EMPTY_MOVESET"); t && m.folder == t) {  // (test aid: a broken move-set)
      std::memset(sp, 0, kEntrance);
      REXLOG_INFO("[svr2011] superstar mods: test: {}'s move-set emptied", m.folder);
    }
    EnsureMoveset(base, sp, m);
  }
}
}  // namespace svr2011

// The select lists' order: sub_82736E00 (the team editor's member list) and
// sub_82734560 (exhibition's) rank each id by its record's +226 (the grid
// tile number: rank = how many keys are smaller), and equal keys take the
// same row. Mods have no tile (0, OwnSelectTile): all of them took one row
// (the last mod won) and the rows they left kept id 0 - a nameless created
// superstar ("DEFAULT"): team members couldn't be picked as the player
// meant, exhibition showed generics (2.0.4). While those sorts run, each
// mod's record has a key of its own after every real one (0x7000 + n).
void ModSortKeys(uint8_t* base, bool on) {
  uint32_t n = 0;
  for (const auto& m : g_mods) {
    const uint32_t si = svr2011::RosterIndex(base, m.slot);
    if (si >= 512) continue;
    uint8_t* key = base + svr2011::RosterEntry(kRecords, kRecordSize, si) + kSelectTile;
    const uint32_t mine = 0x7000 + n++;
    if (on && !Rd16(key)) key[0] = uint8_t(mine >> 8), key[1] = uint8_t(mine);
    else if (!on && Rd16(key) == mine) key[0] = key[1] = 0;
  }
}
REX_EXTERN(__imp__sub_82736E00);
REX_HOOK_RAW(sub_82736E00) {
  ModSortKeys(base, true);
  __imp__sub_82736E00(ctx, base);
  const auto r3 = ctx.r3.u64;
  ModSortKeys(base, false);
  ctx.r3.u64 = r3;
}
namespace svr2011 {
void MixedRosterClass(PPCContext& ctx);  // (roster.cpp: with mixed_gender_matches a men-only list keeps everyone)
}
REX_EXTERN(__imp__sub_82734560);
REX_HOOK_RAW(sub_82734560) {
  svr2011::MixedRosterClass(ctx);
  ModSortKeys(base, true);
  __imp__sub_82734560(ctx, base);
  const auto r3 = ctx.r3.u64;
  ModSortKeys(base, false);
  ctx.r3.u64 = r3;
}

// A roster list is about to be built.
REX_EXTERN(__imp__sub_82736C68);
REX_HOOK_RAW(sub_82736C68) {
  ApplyRecords(base);
  __imp__sub_82736C68(ctx, base);
}

// Owned (DLC-flagged ids must be): mods are - for WWE Universe's rankings
// (sub_825AF0F0's loop) and its owned snapshot (sub_825CA488) only those with
// a Universe entry (universe_mods.cpp: all of them, up to 137).
constexpr uint32_t kUniverseOwnedCallers[] = {0x825AF190, 0x825CA518};
REX_EXTERN(__imp__sub_828C1288);
REX_HOOK_RAW(sub_828C1288) {
  if (ModOf(ctx.r3.u32)) {
    const uint32_t lr = uint32_t(ctx.lr);
    bool universe = false;
    for (uint32_t c : kUniverseOwnedCallers) universe |= lr == c;
    ctx.r3.u64 = !universe || svr2011::UniverseModIn(ctx.r3.u32) ? 1 : 0;
    return;
  }
  __imp__sub_828C1288(ctx, base);
}

// ---- WWE Universe: mods in a side table (universe_mods.cpp)
// Universe keeps 150 superstars (P = *(0x82E407B4) + 0x364B4: 24-byte
// entries at P+16 - 0-49 created, 50-69 DLC, 70-149 a disc list of 80 ids at
// 0x82DACA40 - a rivalry byte per pair at P+3616, match cards from P+14942).
// sub_825B7660(id) gives an id's place: created and DLC ids their own number,
// disc-list ids 70 + their index. Mods taking their id as place wrote past
// the 150 entries (2.0.4/2.0.5 crashes; 0f87e22 kept them out). Now a mod's
// place is a virtual one landing on its side entry, its pairs on side bytes
// (sub_825AD850), and Universe's reset (sub_825B6C60) clears the side table.
// "Is this id present" (sub_828B7078(id): the flag 0x82DB3AE0 + id, read by
// the CHAR/DAT and CHAR/PRO loaders and the roster getters): a mod's id is,
// so the 65 ids the game keeps absent load their placeholder record and
// profile and show like the other mod ids when a mod takes one.
REX_EXTERN(__imp__sub_828B7078);
REX_HOOK_RAW(sub_828B7078) {
  if (ctx.r3.u32 < svr2011::kMaxIds && ModOf(ctx.r3.u32)) {
    ctx.r3.u64 = 1;
    return;
  }
  if (ctx.r3.u32 >= 322) {  // (past the game's 322-byte table: big roster's ids hold mods only)
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_828B7078(ctx, base);
}

// A superstar's kind (sub_828B78C0(id): 1 a stock one 100-321, 2 an added one - the DLC flag +257 -, 3 a Created
// Superstar 0-49, 0 none): its record is read for ids under 322 only, so a mod on big roster's ids 323-511 was
// "none". Online that left its lobby slot waiting for good - the stored superstar block makes the slot ready (state 8)
// for kinds 1-3 only (sub_828A6008), so a lobby with such a pick never started - and its pictures were never asked for.
// A mod is an added one wherever its id is.
REX_EXTERN(__imp__sub_828B78C0);
REX_HOOK_RAW(sub_828B78C0) {
  if (ctx.r3.u32 >= 322 && ctx.r3.u32 < svr2011::kMaxIds && ModOf(ctx.r3.u32)) {
    ctx.r3.u64 = 2;
    return;
  }
  __imp__sub_828B78C0(ctx, base);
}

// A pick (sub_828B8190(id, attire, kind)): id * 100 + attire * 10 + kind when that character's file is there, else
// id * 100 + attire * 10. Nobody (512) has no file, so nobody's pick is 51200 - unless a mod's key is 512: mods are
// keyed from 400, the 113th gets 512 and its ch512.pac is there. Then nobody picks as 51202, which the game doesn't
// take for nobody: Story Designer's NEW (sub_82625988 fills its six cast places with nobody's pick) crashed in
// sub_82750ED8 reading nobody's record. Nobody's pick is 51200 whatever files there are (keys already given stay).
REX_EXTERN(__imp__sub_828B8190);
REX_HOOK_RAW(sub_828B8190) {
  if (ctx.r3.u32 == kNobodyId) {
    ctx.r3.u64 = kNobodyId * 100;
    return;
  }
  __imp__sub_828B8190(ctx, base);
}

// A match slot from a lobby's person (sub_828BA250(L, slot, id, team, attire, kind, r9) - the online hand-off's
// sub_828BB290): ids from 322 empty the slot (sub_8257C1E0), so an online match with big roster's ids 323-511 had
// nobody in it. For such a mod the slot is filled as for any other id: +16 the pick (sub_828B8190(id, attire, r9)),
// +20 the kind (2: the record's +21), the team's bytes.
REX_EXTERN(__imp__sub_828BA250);
REX_HOOK_RAW(sub_828BA250) {
  const uint32_t L = ctx.r3.u32, slot = ctx.r4.u32, id = ctx.r5.u32, team = ctx.r6.u32, kind = ctx.r8.u32;
  if (id < 322 || id >= svr2011::kMaxIds || !ModOf(id)) {
    __imp__sub_828BA250(ctx, base);
    return;
  }
  const uint32_t si = svr2011::RosterIndex(base, id);
  if (si >= 512) {
    __imp__sub_828BA250(ctx, base);
    return;
  }
  PPCContext c = ctx;
  c.r3.u64 = id, c.r4.u64 = ctx.r7.u32, c.r5.u64 = ctx.r9.u32;
  sub_828B8190(c, base);
  Wr32(base + slot + 16, c.r3.u32);
  base[slot + 20] = kind == 2 ? base[svr2011::RosterEntry(kRecords, kRecordSize, si) + 21] : uint8_t(kind);
  if (int32_t(team) != -1) {
    base[slot + 4] = uint8_t(team), base[slot + 12] = 0;
    base[slot + 0] = base[L + team + 130], base[slot + 1] = base[L + team + 136];
    base[slot + 2] = base[L + 113], base[slot + 3] = base[L + team + 114];
  } else {
    base[slot + 0] = 0, base[slot + 12] = 1, base[slot + 1] = 0, base[slot + 2] = 2, base[slot + 3] = 0;
  }
  static std::atomic<int> told{0};
  if (told.fetch_add(1) < 12)
    REXLOG_INFO("[svr2011] superstar mods: match slot for id {} (past 321): pick {} (the game's empties those)", id,
                c.r3.u32);
}

// The online object (*0x82E3DD98, built by sub_824C44F8) keeps the roster's records at +1976 - 242 of 260 bytes,
// by record index, a 322-entry list right after them - and reads a superstar's profile at *(+1968) + id * 1056 +
// 48. Its readers (sub_824C3BA0 records by id through the index, sub_824C3B48 profiles by id) would run past
// both for big roster's indices from 242 / ids from 322: the record comes from the live table's extension instead
// (RosterEntry), the profile from the game's own fallback (sub_828B6938, the live profile). No online test
// reached them (lobby picks, CPU slots, matches); a guard, logged once.
REX_EXTERN(__imp__sub_824C3BA0);
REX_HOOK_RAW(sub_824C3BA0) {
  const uint32_t id = ctx.r3.u32;
  __imp__sub_824C3BA0(ctx, base);
  if (!ctx.r3.u32 || id < 322 || id >= svr2011::kMaxIds) return;
  const uint32_t si = svr2011::RosterIndex(base, id);
  if (si < svr2011::kStockIndices || si >= 512) return;
  ctx.r3.u64 = svr2011::RosterEntry(kRecords, kRecordSize, si);
  static std::atomic<bool> told{false};
  if (!told.exchange(true))
    REXLOG_INFO("[svr2011] superstar mods: online object record for id {} (index {}) - the live table's", id, si);
}
//
// An online ROYAL RUMBLE's CPU entrants (report 93bfd9: the two players saw different matches): every game builds
// them itself, sub_824F0208, from this object's clean tables (the game files' own records and profiles). But with
// the session's ALLOW USER CREATED CONTENT on - the default - sub_824C3B48 answers with the live profile instead,
// which is the player's save: a superstar whose moves one player had changed in CREATE A MOVE-SET came in with other
// moves on each game, and the match split at his first one (LAN, Shawn Michaels, clock 9536). For that caller the
// clean profile now, as with the option off; the players' own picks (sub_824C4C68) keep their changed moves - those
// are sent to everyone. SVR2011_TEST_RUMBLE_OWN_MOVES=1: the game's way.
REX_EXTERN(__imp__sub_824C3B48);
REX_HOOK_RAW(sub_824C3B48) {
  constexpr uint32_t kOnlineObject = 0x82E3DD98, kUserContent = 12;
  const uint32_t from = uint32_t(ctx.lr);
  if (from == 0x824F02B8 || from == 0x824F02E0) {  // (sub_824F0208's two calls)
    static const bool own = std::getenv("SVR2011_TEST_RUMBLE_OWN_MOVES") != nullptr;
    const uint32_t object = Rd32(base + kOnlineObject), who = ctx.r3.u32;
    if (!own && object && who < 322 && Rd32(base + object + kUserContent)) {
      const uint32_t allowed = Rd32(base + object + kUserContent);
      Wr32(base + object + kUserContent, 0);
      __imp__sub_824C3B48(ctx, base);
      Wr32(base + object + kUserContent, allowed);
      static std::atomic<bool> told{false};
      if (!told.exchange(true))
        REXLOG_INFO("[svr2011] online Royal Rumble: the CPU entrants get the game's own moves on every game, not this save's");
      return;
    }
  }
  if (ctx.r3.u32 >= 322 && ctx.r3.u32 < svr2011::kMaxIds) {
    static std::atomic<bool> told{false};
    if (!told.exchange(true)) REXLOG_INFO("[svr2011] superstar mods: online object profile for id {} - the live one", ctx.r3.u32);
    sub_828B6938(ctx, base);
    return;
  }
  __imp__sub_824C3B48(ctx, base);
}

// ---- Lists of "downloaded" superstars that stop at id 321 (report d742a8)
// The game builds some superstar lists by walking ids up to 321 and keeping those of one kind - stock, downloaded
// (DLC-flagged: every superstar mod) or created. Big roster's mods on ids 323-511 were never walked: they showed in
// match select (its lists are the roster's positions and the MODS category) but not in CREATE A MOVE-SET's
// DOWNLOADED SUPERSTAR list nor (the report) Community Creations' moveset lists. Three builders do it alike:
// - sub_82B972C8(screen, kind) - 1 = downloaded; ids +1108, flags +2076, values +3044, 242 of each, the count +4012:
//   CREATE A MOVE-SET's lists (seen in the test);
// - its twin sub_82BA38B8(screen, kind) - 2 = downloaded; +1136, +3184, +5232, 512, +7280;
// - sub_82518F38(screen): kind +33608, 1 = downloaded; ids at +36536, 222 of them, the count at +37424.
// Which of the last two Community Creations' moveset download uses wasn't reached in a test: both are covered. Each
// entry's flag says it can be picked (usable and owned: 1 for a mod) and its value is the superstar's 36-byte roster
// entry's "downloaded" byte (+17, sub_8257AB68(sub_8257B240(id))). A list shorter than 24 is filled up with -1 / 0.
// After the game's build, those mods are added in id order (the game's walk is in id order).
// The 36-byte roster entries (sub_8257B240(id) = 0x82EBE9FC + id * 36) are a table of 322: for ids from 322 the
// address ran on past it - into what follows - so they get entries of their own (zeroed, this run only).
namespace {
constexpr uint32_t kRoster36 = 0x82EBE9FC, kRoster36Size = 36;
uint32_t g_roster36_ext = 0;  // (entries for ids 322 - kMaxIds-1)

// The mods on ids from 322 not already in ids[0..n): in id order.
std::vector<uint32_t> HighModsMissing(const uint8_t* base, uint32_t ids, uint32_t n) {
  std::vector<uint32_t> out;
  if (!svr2011::BigRosterOn()) return out;
  for (uint32_t id : svr2011::SuperstarModIds(false)) {
    if (id < 322 || id >= svr2011::kMaxIds) continue;
    bool there = false;
    for (uint32_t i = 0; i < n && !there; ++i) there = Rd32(base + ids + i * 4) == id;
    if (!there) out.push_back(id);
  }
  std::sort(out.begin(), out.end());
  return out;
}

// Community Creations' list: the real entries (id -1 = the padding), the mods added, padded to 24 again.
void AddHighModsCc(PPCContext& ctx, uint8_t* base, uint32_t screen, uint32_t ids_at, uint32_t flags_at,
                   uint32_t values_at, uint32_t count_at, uint32_t cap) {
  const uint32_t count = std::min(Rd32(base + screen + count_at), cap);
  uint32_t n = 0;
  while (n < count && Rd32(base + screen + ids_at + n * 4) != 0xFFFFFFFFu) ++n;
  const auto add = HighModsMissing(base, screen + ids_at, n);
  if (add.empty()) return;
  uint32_t added = 0;
  for (uint32_t id : add) {
    if (n >= cap) break;
    PPCContext c = ctx;
    c.r3.u64 = id;
    sub_8257B240(c, base);
    sub_8257AB68(c, base);
    Wr32(base + screen + ids_at + n * 4, id);
    Wr32(base + screen + flags_at + n * 4, 1);
    Wr32(base + screen + values_at + n * 4, c.r3.u32);
    ++n, ++added;
  }
  for (uint32_t i = n; i < 24 && i < cap; ++i) {  // (the game's padding, after them)
    Wr32(base + screen + ids_at + i * 4, 0xFFFFFFFFu);
    Wr32(base + screen + flags_at + i * 4, 0);
    Wr32(base + screen + values_at + i * 4, 0);
  }
  Wr32(base + screen + count_at, std::max<uint32_t>(n, 24));
  static std::atomic<int> told{0};
  if (told.fetch_add(1) < 6)
    REXLOG_INFO("[svr2011] superstar mods: a downloaded superstars list (CAM / CC) - {} mod(s) from id 322 added ({} in all)",
                added, n);
}
}  // namespace

// Test aid SVR2011_TEST_LIST_TRACE=1: each superstar list build below logged (its kind, caller, count before the
// mods were added) - which screen fills which list (report 8d4a89).
bool ListTrace() {
  static const bool on = std::getenv("SVR2011_TEST_LIST_TRACE") != nullptr;
  return on;
}
void TraceList(const char* fn, uint32_t screen, uint32_t kind, uint32_t lr, uint32_t count) {
  if (!ListTrace()) return;
  static std::atomic<int> n{0};
  if (n.fetch_add(1) < 200)
    REXLOG_INFO("[svr2011] superstar mods: test - list {} screen {:08X} kind {} from {:08X}: {} entries", fn, screen, kind,
                lr, count);
}

REX_EXTERN(__imp__sub_8257B240);
REX_HOOK_RAW(sub_8257B240) {
  const uint32_t id = ctx.r3.u32;
  if (id >= 322 && id < svr2011::kMaxIds && svr2011::BigRosterOn()) {
    if (!g_roster36_ext && g_memory) {
      g_roster36_ext = g_memory->SystemHeapAlloc((svr2011::kMaxIds - 322) * kRoster36Size, 0x10);
      // (each as the game starts its own - sub_8257AA18: +4 24, +16 1 "can be edited" -, not all zeros)
      if (g_roster36_ext)
        for (uint32_t i = 0; i < svr2011::kMaxIds - 322; ++i) {
          std::memset(base + g_roster36_ext + i * kRoster36Size, 0, kRoster36Size);
          CallR3(ctx, base, sub_8257AA18, g_roster36_ext + i * kRoster36Size);
        }
    }
    if (g_roster36_ext) {
      ctx.r3.u64 = g_roster36_ext + (id - 322) * kRoster36Size;
      return;
    }
  }
  __imp__sub_8257B240(ctx, base);
}

// The same entries' other two ways in, by id with no check, went past the game's 322 for big roster's mods (report
// 4f149c): sub_8257BC70(id, entry) writes one (CREATE A MOVE-SET's save: over what follows the table, and the mod's
// own entry stayed as it was - CREATE A MOVE-SET locks a set whose entry says downloaded (+17) and not to be edited
// (+16)), sub_8257B210(id) reads its first word.
REX_EXTERN(__imp__sub_8257BC70);
REX_HOOK_RAW(sub_8257BC70) {
  const uint32_t id = ctx.r3.u32, from = ctx.r4.u32;
  if (id >= 322 && id < svr2011::kMaxIds && svr2011::BigRosterOn()) {
    const uint32_t to = CallR3(ctx, base, sub_8257B240, id);
    if (from && to) std::memmove(base + to, base + from, kRoster36Size);
    ctx.r3.u64 = to;
    return;
  }
  __imp__sub_8257BC70(ctx, base);
}
REX_EXTERN(__imp__sub_8257B210);
REX_HOOK_RAW(sub_8257B210) {
  const uint32_t id = ctx.r3.u32;
  if (id >= 322 && id < svr2011::kMaxIds && svr2011::BigRosterOn()) {
    ctx.r3.u64 = Rd32(base + CallR3(ctx, base, sub_8257B240, id));
    return;
  }
  __imp__sub_8257B210(ctx, base);
}

REX_EXTERN(__imp__sub_82518F38);
REX_HOOK_RAW(sub_82518F38) {
  const uint32_t screen = ctx.r3.u32;
  const uint32_t lr_cc = uint32_t(ctx.lr);
  __imp__sub_82518F38(ctx, base);
  // A cap of 220, not the table's 222 (report 155f7d): sub_825197B0 rounds the count up to whole pages of 10 (+33600)
  // and the rows' value pass sub_82519338 walks that many - 230 from a count of 221 or 222, so rows 222-229 read
  // the fields after the 222-slot id table (+37424 on) as ids and sub_8257B240 / sub_8257AB68 read past memory
  // (access violation at lr 825193F0 switching CREATE A MOVE-SET's tabs). Rows up to 220 stay in the table; the
  // ones the page adds past the count hold id 0, as the game's own lists do.
  // Test aid SVR2011_TEST_CC_LIST_CAP=<n>: another cap (222: the rows as 2.2.5 left them, to see the crash).
  static const uint32_t kCap = [] {
    const char* e = std::getenv("SVR2011_TEST_CC_LIST_CAP");
    const int v = e ? std::atoi(e) : 0;
    constexpr uint32_t kTable = 222, kPage = 10;  // (the id table's slots; sub_825197B0's page)
    return v > 0 && v <= int(kTable) ? uint32_t(v) : kTable / kPage * kPage;
  }();
  constexpr uint32_t kKind = 33608, kIds = 36536, kCount = 37424;
  TraceList("82518F38", screen, Rd32(base + screen + kKind), lr_cc, Rd32(base + screen + kCount));
  if (Rd32(base + screen + kKind) != 1) return;  // (DOWNLOADED SUPERSTAR)
  const uint32_t had = Rd32(base + screen + kCount);
  constexpr uint32_t kTable = 222;  // (the id table's slots: the game's own rows are in it)
  const uint32_t own = std::min(had, kTable);
  std::vector<uint32_t> rows;
  for (uint32_t i = 0; i < own; ++i) rows.push_back(Rd32(base + screen + kIds + i * 4));
  const auto add = HighModsMissing(base, screen + kIds, own);
  rows.insert(rows.end(), add.begin(), add.end());
  // More than the cap (report a2068b: 228 superstar mods, about 238 rows - the 18 newest, big roster's highest ids,
  // were the ones cut): the screen holds 230 rows at most in arrays of its own, read by code that can't all be
  // redirected (sub_82519338 among them - report 155f7d), so the oldest mods give way: the DLC's superstars and the
  // newest installs (manifest.txt's time, else the folder's) keep their rows, in the list's own order.
  std::vector<std::string> left_out;
  if (rows.size() > kCap) {
    std::vector<std::pair<int64_t, uint32_t>> mods;  // (install time, id)
    for (uint32_t id : rows)
      if (const Mod* m = ModOf(id)) {
        std::error_code ec;
        auto t = fs::last_write_time(m->dir / "manifest.txt", ec);
        if (ec) t = fs::last_write_time(m->dir, ec);
        mods.emplace_back(ec ? INT64_MIN : int64_t(t.time_since_epoch().count()), id);
      }
    std::sort(mods.begin(), mods.end());  // (oldest first; ties by id)
    std::vector<uint32_t> out;
    for (size_t k = 0; k < mods.size() && rows.size() - out.size() > kCap; ++k) out.push_back(mods[k].second);
    std::vector<uint32_t> kept;
    for (uint32_t id : rows)
      if (std::find(out.begin(), out.end(), id) == out.end()) kept.push_back(id);
    if (kept.size() > kCap) kept.resize(kCap);  // (the game's own rows alone past it: as before)
    for (uint32_t id : out)
      if (const Mod* m = ModOf(id)) left_out.push_back(m->name.empty() ? m->folder : m->name);
    rows = std::move(kept);
  }
  const uint32_t n = uint32_t(rows.size());
  for (uint32_t i = 0; i < n; ++i) Wr32(base + screen + kIds + i * 4, rows[i]);
  if (n != had) Wr32(base + screen + kCount, n);
  if (!left_out.empty()) {
    static std::atomic<int> told_out{0};
    if (told_out.fetch_add(1) < 6) {
      std::string names;
      for (const auto& nm : left_out) names += (names.empty() ? "" : ", ") + nm;
      REXLOG_WARN("[svr2011] superstar mods: Community Creations' superstar list holds {} - the {} oldest mod(s) left "
                  "out: {}", kCap, left_out.size(), names);
    }
  }
  if (add.empty()) return;
  static std::atomic<int> told{0};
  if (told.fetch_add(1) < 6)
    REXLOG_INFO("[svr2011] superstar mods: CREATE A MOVE-SET's downloaded list - {} mod(s) from id 322 added ({} in all)",
                add.size(), n);
}

// The same list's rows: which can be picked (report e41776). sub_82519130(screen) clears a flag per row (screen
// +34620 + 4i, the ids at +36536) and sets it for kind 1 only when the id is "downloaded" (sub_828B6CD0), usable and
// owned (and, while +37444 is 0, sub_8257B210(id)). sub_828B6CD0 answers 0 for every id from 322 before it reads the
// record, so big roster's mods - added to the list above - were rows that couldn't be picked: Community Creations'
// move-set download offered no big roster superstar to apply it to (397df159 made the apply itself take them). A
// big roster mod's row gets the flag as the game gives a mod below 322 (+37444 0: sub_8257B210 still asked).
REX_EXTERN(__imp__sub_82519130);
REX_HOOK_RAW(sub_82519130) {
  const uint32_t screen = ctx.r3.u32;
  const PPCContext entry = ctx;
  __imp__sub_82519130(ctx, base);
  constexpr uint32_t kKind = 33608, kFlags = 34620, kIds = 36536, kCount = 37424, kAny = 37444, kCap = 222;
  static const bool stock = std::getenv("SVR2011_TEST_CC_LIST_STOCK") != nullptr;  // (test aid: the game's flags only)
  if (stock || !screen || !svr2011::BigRosterOn() || Rd32(base + screen + kKind) != 1) return;
  const uint32_t n = std::min(Rd32(base + screen + kCount), kCap);
  const bool any = Rd32(base + screen + kAny) != 0;
  int set = 0;
  PPCContext c = entry;
  for (uint32_t i = 0; i < n; ++i) {
    const uint32_t id = Rd32(base + screen + kIds + i * 4);
    if (id < 322 || id >= svr2011::kMaxIds || !ModOf(id) || Rd32(base + screen + kFlags + i * 4)) continue;
    if (!any && !CallR3(c, base, sub_8257B210, id)) continue;
    Wr32(base + screen + kFlags + i * 4, 1), ++set;
  }
  if (ListTrace() || set) {
    static std::atomic<int> told{0};
    if (told.fetch_add(1) < 6)
      REXLOG_INFO("[svr2011] superstar mods: Community Creations' superstar list - {} big roster mod(s) can be picked "
                  "({} rows, all ids {})", set, n, any ? "offered" : "with data");
  }
}

namespace svr2011 {
// Test aid SVR2011_TEST_CC_LIST=1 (report e41776): once, a while after the save is loaded, Community Creations'
// superstar list is built on a scratch screen by the game's own builders - sub_82518F38 (kind 1, downloaded, any id
// offered) then sub_82519130 (the rows' pick flags) - and the rows logged: ids from 322 and how many can be picked.
// _STOCK=1: the game's flags only (the fix left out).
void CcListTest(PPCContext& ctx, uint8_t* base) {
  static const bool on = std::getenv("SVR2011_TEST_CC_LIST") != nullptr;
  static int frames = 0;
  if (!on || !g_save_loaded || !g_memory || ++frames != 600) return;
  constexpr uint32_t kSize = 40960, kKind = 33608, kFlags = 34620, kIds = 36536, kCount = 37424, kAny = 37444;
  const uint32_t s = g_memory->SystemHeapAlloc(kSize, 0x10);
  if (!s) return;
  std::memset(base + s, 0, kSize);
  Wr32(base + s + kKind, 1);
  Wr32(base + s + kAny, 1);
  // =junk: the words after the id table (+37428 on, a real screen's other fields; +37444 kept) hold junk, as on
  // the player's screen in report 155f7d - rows read past the table then crash as they did.
  if (const char* v = std::getenv("SVR2011_TEST_CC_LIST"); v && std::strcmp(v, "junk") == 0)
    for (uint32_t at = 37428; at < 36536 + 230 * 4; at += 4)
      if (at != kAny) Wr32(base + s + at, 0xA1A09D0Au);
  CallR3(ctx, base, sub_82518F38, s);
  CallR3(ctx, base, sub_82519130, s);
  // The page rows (sub_825197B0: the count rounded up to 10s at +33600) and their value pass (sub_82519338, which
  // crashed in report 155f7d when the rows ran past the 222-slot table).
  CallR3(ctx, base, sub_825197B0, s);
  CallR3(ctx, base, sub_82519338, s);
  REXLOG_INFO("[svr2011] superstar mods: test - CC superstar list: count {}, page rows {} (the table holds 222)",
              Rd32(base + s + kCount), Rd32(base + s + 33600));
  const uint32_t n = std::min<uint32_t>(Rd32(base + s + kCount), 222);
  uint32_t high = 0, high_on = 0, low = 0, low_on = 0;
  std::string ids;
  for (uint32_t i = 0; i < n; ++i) {
    const uint32_t id = Rd32(base + s + kIds + i * 4), on_ = Rd32(base + s + kFlags + i * 4) != 0;
    if (id >= 322) {
      ++high, high_on += on_;
      if (ids.size() < 120) ids += fmt::format(" {}{}", id, on_ ? "" : "(off)");
    } else {
      ++low, low_on += on_;
    }
  }
  REXLOG_INFO("[svr2011] superstar mods: test - CC superstar list: {} rows; ids below 322: {} ({} can be picked); "
              "from 322: {} ({} can be picked):{}", n, low, low_on, high, high_on, ids);
}
}  // namespace svr2011

REX_EXTERN(__imp__sub_82B972C8);
REX_HOOK_RAW(sub_82B972C8) {
  const uint32_t screen = ctx.r3.u32, kind = ctx.r4.u32;
  const PPCContext entry = ctx;
  __imp__sub_82B972C8(ctx, base);
  TraceList("82B972C8", screen, kind, uint32_t(entry.lr), Rd32(base + screen + 4012));
  if (kind != 1) return;
  PPCContext c = entry;
  AddHighModsCc(c, base, screen, 1108, 2076, 3044, 4012, 242);
  // Test aid SVR2011_TEST_CC_APPLY=<from id>,<to id>: once, at this list (CREATE A MOVE-SET -> DOWNLOADED SUPERSTAR),
  // the game's own move-set apply - sub_82B94DF0, what Community Creations' download calls (sub_82519C60) - with a
  // move-set made of <from>'s moves (his profile's 224 slots; no created finishers) onto <to>. The target's
  // finisher / signature slots are logged before and after, and each later time this list is built (a restart:
  // what was saved).
  static const std::pair<int, int> apply = [] {
    int a = -1, b = -1;
    if (const char* e = std::getenv("SVR2011_TEST_CC_APPLY")) std::sscanf(e, "%d,%d", &a, &b);
    return std::make_pair(a, b);
  }();
  if (apply.first < 0 || apply.second < 0 || !g_memory) return;
  const auto moves = [&](uint32_t id) {
    PPCContext p = entry;
    p.r3.u64 = id;
    sub_828B6938(p, base);
    std::string s;
    for (uint32_t k = 0; k < 8 && p.r3.u32; ++k) s += (k ? " " : "") + std::to_string(Rd16(base + p.r3.u32 + 0x1E + k * 2));
    return std::make_pair(p.r3.u32, s);
  };
  const auto before = moves(uint32_t(apply.second));
  REXLOG_INFO("[svr2011] test: CC apply - id {} profile {:08X}, slots 0x01E-0x02C now {}", apply.second, before.first,
              before.second);
  static bool applied = false;
  if (applied || std::getenv("SVR2011_TEST_CC_APPLY_LOOK")) return;  // (_LOOK: the check after a restart only)
  applied = true;
  const uint32_t buf = g_memory->SystemHeapAlloc(1024, 0x10);
  const auto from = moves(uint32_t(apply.first));
  if (!buf || !from.first) return;
  std::memset(base + buf, 0, 1024);
  std::memcpy(base + buf, base + from.first, 448);  // (the 224 move slots; +520 / +736: no created finishers)
  PPCContext a = entry;
  a.r3.u64 = buf, a.r4.u64 = uint32_t(apply.second), a.r5.u64 = 0;
  sub_82B94DF0(a, base);
  REXLOG_INFO("[svr2011] test: CC apply - {}'s moves ({}) applied to id {}: now {}", apply.first, from.second,
              apply.second, moves(uint32_t(apply.second)).second);
}

REX_EXTERN(__imp__sub_82BA38B8);
REX_HOOK_RAW(sub_82BA38B8) {
  const uint32_t screen = ctx.r3.u32, kind = ctx.r4.u32;
  const PPCContext entry = ctx;
  __imp__sub_82BA38B8(ctx, base);
  TraceList("82BA38B8", screen, kind, uint32_t(entry.lr), Rd32(base + screen + 7280));
  if (kind != 2) return;
  PPCContext c = entry;
  AddHighModsCc(c, base, screen, 1136, 3184, 5232, 7280, 512);
}

REX_EXTERN(__imp__sub_825B75A8);
REX_HOOK_RAW(sub_825B75A8) {  // (id, need owned) -> in Universe
  if (ModOf(ctx.r3.u32) && !svr2011::UniverseModIn(ctx.r3.u32)) {  // (a mod past the side table's room)
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_825B75A8(ctx, base);
}
REX_EXTERN(__imp__sub_825B7660);
namespace {
// The game's own place for an id that isn't a mod. Its code answers a "downloaded" superstar (record +257) with his
// id, meant for the DLC ids 50-69. A non-mod id of 150 or more with +257 set - a removed mod's record a save kept on a
// pool id such as 151 (the pool ids lose only "selectable", not +257), or a package made for another game - got a
// place past the 150 entries: its entry (P+16 + 24 place) and its pairs (sub_825AD850's index past 11,325) wrote
// over the rivalry table, the first match cards and the weekly pass's saved registers (the Anthology's Universe
// crash in sub_825AC640). Such an id has no place: -1, what the game answers for an id not in Universe.
constexpr int64_t kGamePlaces = 150;
int64_t GamePlace(PPCContext& ctx, uint8_t* base) {
  const uint32_t id = ctx.r3.u32, lr = uint32_t(ctx.lr);
  __imp__sub_825B7660(ctx, base);
  const int64_t place = int64_t(int32_t(ctx.r3.u32));
  if (place < kGamePlaces) return place;
  static std::atomic<int> told{0};
  if (told.fetch_add(1) < 8)
    REXLOG_WARN("[svr2011] universe: id {} is flagged downloaded but has no place of its own (the game gave place {}, "
                "past the 150): not in Universe (lr {:08X})", id, place, lr);
  return -1;
}
int64_t UniversePlace(PPCContext& ctx, uint8_t* base, uint32_t id) {  // (any id: the game's place, a mod's side one)
  if (ModOf(id)) return svr2011::UniverseModPlace(base, id);
  const auto saved = ctx;
  ctx.r3.u64 = id;
  const int64_t place = GamePlace(ctx, base);
  ctx = saved;
  return place;
}
}  // namespace
REX_HOOK_RAW(sub_825B7660) {  // (id) -> Universe place, -1: none
  if (ModOf(ctx.r3.u32)) {
    ctx.r3.u64 = uint64_t(svr2011::UniverseModPlace(base, ctx.r3.u32));
    return;
  }
  ctx.r3.u64 = uint64_t(GamePlace(ctx, base));
}
REX_EXTERN(__imp__sub_825B7B40);
// (id, id) -> 1: the two may team up - both in Universe, not in one team already, and not both in teams. Its
// callers: after a match the partners' join step (sub_825C3498: one joins the other's team, sub_828C0F50 adds with
// no check of its own) and a new team (sub_825ACFF8).
REX_HOOK_RAW(sub_825B7B40) {
  const uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
  if (a == b) {  // (one superstar twice on a side - same_superstar_twice: no team with himself)
    ctx.r3.u64 = 0;
    return;
  }
  if (ModOf(a) || ModOf(b)) {  // (its own code looks ids up in the disc list: a mod's answered here)
    bool ok = UniversePlace(ctx, base, a) != -1 && UniversePlace(ctx, base, b) != -1;
    if (ok) {  // (its team rules, as its own code has them: this answer once skipped them, and after each match
      // a stock partner of a mod joined their team again - report a6aa1e: Matt Hardy 3 times in THE HARDYS)
      const auto saved = ctx;
      const auto team = [&](uint32_t x, uint32_t y) {  // sub_828C0650(x, y, nobody): the team that has both, -1
        ctx = saved;
        ctx.r3.u64 = x, ctx.r4.u64 = y, ctx.r5.u64 = 0x200;
        sub_828C0650(ctx, base);
        return int32_t(ctx.r3.u32);
      };
      ok = team(a, b) == -1 && (team(a, 0x200) == -1 || team(b, 0x200) == -1);
      ctx = saved;
    }
    ctx.r3.u64 = ok ? 1 : 0;
    return;
  }
  __imp__sub_825B7B40(ctx, base);
}
namespace {
// The rivalry table sub_825AD850's caller adds the index to, read from the caller's registers (at the callee's entry
// they are still the caller's). Its 7 callers (the whole exe searched): a table object's +4 or +12, or P+3616
// itself - and some objects are copies (sub_825C2BA0 -> sub_825AD950 on a stack copy). 0: not known.
uint32_t PairTable(const PPCContext& ctx, uint8_t* base) {
  const uint32_t lr = uint32_t(ctx.lr);
  const uint32_t save = Rd32(base + 0x82E407B4);
  const uint32_t own = save ? save + 0x364B4 + 3616 : 0;  // (Universe's own: P+3616)
  auto at = [&](uint32_t obj, uint32_t off) { return obj ? Rd32(base + obj + off) : 0u; };
  if (lr >= 0x825AF908) return at(SVR_CALLER_NV(ctx, r31), 4);   // sub_825AF908: obj r31, *(obj+4)
  if (lr >= 0x825AF800) return own;                  // sub_825AF800: sub_8257A490 + 3616
  if (lr >= 0x825AECE8) return at(SVR_CALLER_NV(ctx, r27), 12);  // sub_825AECE8: obj r27, *(obj+12)
  if (lr >= 0x825ADA48) return own;                  // sub_825ADA48: only tests -1
  if (lr >= 0x825AD9C8) return at(SVR_CALLER_NV(ctx, r31), 4);   // sub_825AD9C8: obj r31
  if (lr >= 0x825AD950) return at(SVR_CALLER_NV(ctx, r31), 4);   // sub_825AD950: obj r31
  if (lr >= 0x825AD8E0) return at(SVR_CALLER_NV(ctx, r30), 4);   // sub_825AD8E0: obj r30
  return 0;
}
}  // namespace
REX_EXTERN(__imp__sub_825AD850);
REX_HOOK_RAW(sub_825AD850) {  // (id, id) -> the pair's rivalry index from the caller's table, -1: none
  const uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
  if (ModOf(a) || ModOf(b)) {
    const uint32_t lr = uint32_t(ctx.lr);
    const uint32_t table = lr >= 0x825AD8E0 && lr < 0x825AFA00 ? PairTable(ctx, base) : 0;
    if (!table) {  // (a caller not known: no pair - -1, the game's own answer for a pair without a rivalry)
      // (seen: lr 825CA4C0, the return of sub_825B05E8 - the hub's title rankings, built at its start, ask without a
      // table of ours to read. Harmless: report 040cba's crashes, 15-30 minutes later in matches, were elsewhere)
      static bool said = false;
      if (!said) {
        said = true;
        REXLOG_INFO("[svr2011] universe mods: rivalry pair asked from lr {:08X} - no rivalry (a caller without a table of ours; the game's answer for no pair)", lr);
      }
      ctx.r3.u64 = uint64_t(int64_t(-1));
      return;
    }
    const int64_t pa = ModOf(a) ? 0 : UniversePlace(ctx, base, a), pb = ModOf(b) ? 0 : UniversePlace(ctx, base, b);
    // (the weekly relationship pass's working copy lives in sub_825C3D70's stack frame, just above this call's
    // stack pointer: universe_mods.h)
    const uint32_t sp = ctx.r1.u32;
    const bool working_copy = table > sp && table - sp < 0x10000;
    ctx.r3.u64 = uint64_t(svr2011::UniverseModPair(base, table, a, pa, b, pb, working_copy));
    return;
  }
  __imp__sub_825AD850(ctx, base);
  // (the game's index from two places below 150 is 11,322 at most - GamePlace keeps them there; one from 11,325 on
  // would be past the rivalry bytes, on the match cards: no pair)
  if (const int64_t index = int64_t(int32_t(ctx.r3.u32)); index >= 11325) {
    static std::atomic<int> told{0};
    if (told.fetch_add(1) < 8)
      REXLOG_WARN("[svr2011] universe: rivalry pair {} / {} gave index {}, past the table: no pair", a, b, index);
    ctx.r3.u64 = uint64_t(int64_t(-1));
  }
}
REX_EXTERN(__imp__sub_825B6C60);
REX_HOOK_RAW(sub_825B6C60) {  // Universe's reset (its tables cleared): the mods' side table too
  const uint32_t universe = ctx.r3.u32;
  __imp__sub_825B6C60(ctx, base);
  svr2011::UniverseModsReset(base, universe);
}
REX_EXTERN(__imp__sub_82589198);
REX_HOOK_RAW(sub_82589198) {
  if (ModOf(ctx.r3.u32)) {
    ctx.r3.u64 = 1;
    return;
  }
  __imp__sub_82589198(ctx, base);
}

// ---- Per-mod save files (per_mod_saves, experimental, off by default)
// A mod superstar's save data - its slot's 260-byte record, 1056-byte profile and 40-byte entry (block B +0x3E648 +
// index * 40; the other per-id looking tables of block A aren't per id: +0x2FE04 is 26,280 bytes, +0x364AC 8) -
// lives in <saves>\.mods\<folder>.dat instead of SaveData.dat. At each save the game builds, every mod slot gets its
// stub - the slot as the game loads it before any mod (the placeholder record, profile and entry) - and the mod's
// own bytes go to its file; after the write they're put back. The save then holds no mod data: a mod uninstalled
// leaves it clean, and a 2.1.8 game reads it as ever. At start each mod's file (its fingerprint matching - an
// updated mod starts from its own defaults, as a stale profile does) seeds what the slot keeps (g_kept): a save's
// stub there takes it back (ApplyRecords). The link to the save is mod_profiles.txt (slot, folder, fingerprint).
// Turning it on: the save folder is backed up first (SaveBackups\per_mod_saves_<time>), the first save moves the
// data out. Turning it off: the files still seed the slots once (.mods\.on is there), the next save folds them back.
//
// File (big-endian): "SVRMODSV", u32 1, u16 n + folder, u16 n + version, u32 fingerprint, u16 the id it held,
// u32 the blocks' CRC-32, then blocks of u32 tag + u32 size + bytes: 'REC ' 260, 'PRO ' 1056, 'E40 ' 40. Unknown
// tags are skipped.
constexpr uint32_t kEntries40 = 0x82E7C918 + 0x3E648, kEntry40Size = 40;
constexpr char kModSaveMagic[8] = {'S', 'V', 'R', 'M', 'O', 'D', 'S', 'V'};

namespace {
struct ModSave {
  svrfmt::Bytes record, profile, entry;
  uint32_t own = 0;  // ('OWN ' block, from 2.2.8: the OwnHash of the mod's own profile when the file was written)
  bool has_own = false;
  uint32_t own_moves = 0, own_entrance = 0;  // ('OWNP' block, 2.2.8's split: OwnHashMoves / OwnHashEntrance of it)
  bool has_parts = false;
  bool take_moves = false, take_entrance = false;  // (read back: the part(s) to take from the mod's new version)
};
std::map<uint32_t, svrfmt::Bytes> g_stub_record, g_stub_entry;  // slot -> as the game loaded it, before any mod
std::map<uint32_t, svrfmt::Bytes> g_saved_entry;                // slot -> the .dat's 40-byte entry, to put back
std::map<uint32_t, ModSave> g_live_while_saving;                // slot -> the mod's bytes while the save is written
std::map<std::string, svrfmt::Bytes> g_mod_save_written;         // folder -> the file's bytes last written
bool g_mod_saves_on = false, g_mod_saves_fold = false;

fs::path ModSavesDir() { return g_save_file.empty() ? fs::path() : g_save_file.parent_path() / ".mods"; }  // (a dot folder: the saves layer takes any other entry in Saves for a save package - a "Mods" folder crashed the game)

uint32_t Crc32(const uint8_t* p, size_t n) {
  uint32_t c = 0xFFFFFFFFu;
  for (size_t i = 0; i < n; ++i) {
    c ^= p[i];
    for (int k = 0; k < 8; ++k) c = c >> 1 ^ (0xEDB88320u & (0u - (c & 1)));
  }
  return ~c;
}

void Put32(svrfmt::Bytes& o, uint32_t v) {
  for (int s = 24; s >= 0; s -= 8) o.push_back(uint8_t(v >> s));
}
void PutStr(svrfmt::Bytes& o, const std::string& s) {
  o.push_back(uint8_t(s.size() >> 8)), o.push_back(uint8_t(s.size()));
  o.insert(o.end(), s.begin(), s.end());
}

svrfmt::Bytes ModSaveFile(const Mod& m, const ModSave& s) {
  svrfmt::Bytes blocks;
  for (const auto& [tag, data] : {std::pair<uint32_t, const svrfmt::Bytes*>{0x52454320, &s.record},
                                  {0x50524F20, &s.profile}, {0x45343020, &s.entry}})
    if (!data->empty()) Put32(blocks, tag), Put32(blocks, uint32_t(data->size())), blocks.insert(blocks.end(), data->begin(), data->end());
  if (s.has_own) Put32(blocks, 0x4F574E20), Put32(blocks, 4), Put32(blocks, s.own);  // ('OWN ': older games skip it)
  if (s.has_parts)  // ('OWNP': 2.2.7.1 and older skip it)
    Put32(blocks, 0x4F574E50), Put32(blocks, 8), Put32(blocks, s.own_moves), Put32(blocks, s.own_entrance);
  svrfmt::Bytes o(kModSaveMagic, kModSaveMagic + 8);
  Put32(o, 1);
  PutStr(o, m.folder);
  PutStr(o, m.version);
  Put32(o, Fingerprint(m));
  o.push_back(uint8_t(m.slot >> 8)), o.push_back(uint8_t(m.slot));
  Put32(o, Crc32(blocks.data(), blocks.size()));
  o.insert(o.end(), blocks.begin(), blocks.end());
  return o;
}

// A mod's file read back: false when it's missing, damaged, another mod's or made for another version (fingerprint).
bool ReadModSave(const Mod& m, ModSave& s) {
  svrfmt::Bytes d;
  if (!svrfmt::ReadFile((ModSavesDir() / (m.folder + ".dat")).string(), d) || d.size() < 22 ||
      std::memcmp(d.data(), kModSaveMagic, 8) || Rd32(d.data() + 8) != 1)
    return false;
  size_t at = 12;
  auto str = [&](std::string& out) {
    if (at + 2 > d.size()) return false;
    const size_t n = Rd16(d.data() + at);
    if (at + 2 + n > d.size()) return false;
    out.assign(reinterpret_cast<const char*>(d.data() + at + 2), n), at += 2 + n;
    return true;
  };
  std::string folder, version;
  if (!str(folder) || !str(version) || at + 10 > d.size() || folder != m.folder) return false;
  const uint32_t fingerprint = Rd32(d.data() + at), crc = Rd32(d.data() + at + 6);
  at += 10;
  if (Crc32(d.data() + at, d.size() - at) != crc) {
    REXLOG_WARN("[svr2011] per-mod saves: {}.dat is damaged - its defaults instead", m.folder);
    return false;
  }
  // Test aid SVR2011_TEST_MOD_SAVE_ANY=1: a .dat made by hand (no fingerprint of the mod's own) is taken.
  static const bool any = std::getenv("SVR2011_TEST_MOD_SAVE_ANY") != nullptr;
  while (at + 8 <= d.size()) {
    const uint32_t tag = Rd32(d.data() + at), n = Rd32(d.data() + at + 4);
    if (at + 8 + n > d.size()) break;
    const svrfmt::Bytes b(d.data() + at + 8, d.data() + at + 8 + n);
    if (tag == 0x52454320 && n == kRecordSize) s.record = b;
    else if (tag == 0x50524F20 && n == kProfileSize) s.profile = b;
    else if (tag == 0x45343020 && n == kEntry40Size) s.entry = b;
    else if (tag == 0x4F574E20 && n == 4) s.own = Rd32(b.data()), s.has_own = true;
    else if (tag == 0x4F574E50 && n == 8) s.own_moves = Rd32(b.data()), s.own_entrance = Rd32(b.data() + 4), s.has_parts = true;
    at += 8 + n;
  }
  // (another version of the mod: as CheckSavedProfiles - a profile never edited (own= matches) takes the mod's new
  // defaults; one the player edited, or a file from before 2.2.8, is kept)
  if (!SameVersion(m, fingerprint) && any) {
    REXLOG_INFO("[svr2011] per-mod saves: test - {}.dat taken whatever its fingerprint (SVR2011_TEST_MOD_SAVE_ANY)", m.folder);
  } else if (!SameVersion(m, fingerprint)) {
    static const bool old_rule = std::getenv("SVR2011_TEST_SLOT_OLD_RULE") != nullptr;
    const bool whole = s.profile.size() == kProfileSize;
    const bool moves_unedited = whole && s.has_parts && OwnHashMoves(s.profile.data()) == s.own_moves;
    const bool entrance_unedited = whole && s.has_parts && OwnHashEntrance(s.profile.data()) == s.own_entrance;
    if (old_rule || (s.has_parts ? moves_unedited && entrance_unedited
                                 : s.has_own && whole && OwnHash(s.profile.data()) == s.own)) {
      REXLOG_INFO("[svr2011] per-mod saves: {}.dat was made for another version of the mod and never edited - its "
                  "new defaults instead", m.folder);
      return false;
    }
    if (s.has_parts && moves_unedited != entrance_unedited) {  // (2.2.8's split: the unedited part takes the update)
      s.take_moves = moves_unedited, s.take_entrance = entrance_unedited;
      REXLOG_INFO("[svr2011] per-mod saves: {}.dat was made for another version of the mod - the {} the player didn't "
                  "edit take the update, the player's {} kept", m.folder, moves_unedited ? "moves" : "entrance",
                  moves_unedited ? "entrance" : "moves");
    } else {
      REXLOG_INFO("[svr2011] per-mod saves: {}.dat was made for another version of the mod - the player's profile kept",
                  m.folder);
    }
  }
  g_mod_save_written[m.folder] = std::move(d);
  return !s.record.empty() && !s.profile.empty();
}

void WriteModSave(const Mod& m, const ModSave& s) {
  const svrfmt::Bytes f = ModSaveFile(m, s);
  if (const auto it = g_mod_save_written.find(m.folder); it != g_mod_save_written.end() && it->second == f) return;
  std::error_code ec;
  fs::create_directories(ModSavesDir(), ec);
  const fs::path to = ModSavesDir() / (m.folder + ".dat"), part = fs::path(to).concat(".tmp");
  if (FILE* o = std::fopen(part.string().c_str(), "wb")) {
    const bool ok = std::fwrite(f.data(), 1, f.size(), o) == f.size();
    std::fclose(o);
    if (ok) fs::rename(part, to, ec);
    if (ok && !ec) {
      g_mod_save_written[m.folder] = f;
      REXLOG_INFO("[svr2011] per-mod saves: {} (id {}) written to .mods\\{}.dat", m.name, m.slot, m.folder);
      return;
    }
  }
  REXLOG_WARN("[svr2011] per-mod saves: {}.dat could not be written", m.folder);
}

// The slots' stubs: the record and entry as the game's first CHAR/DAT load leaves them (before ApplyRecords), the
// profile CHAR/PRO's placeholder (g_blank).
void RecordStubs(uint8_t* base) {
  for (const auto& m : g_mods) {
    const uint32_t si = svr2011::RosterIndex(base, m.slot);
    if (si >= 512 || g_stub_record.count(m.slot)) continue;
    const uint8_t* sr = base + svr2011::RosterEntry(kRecords, kRecordSize, si);
    if (!std::strncmp(reinterpret_cast<const char*>(sr + kFullName), m.name.c_str(), kNameLen - 1)) continue;
    g_stub_record[m.slot].assign(sr, sr + kRecordSize);
    const uint8_t* se = base + svr2011::RosterEntry(kEntries40, kEntry40Size, si);
    g_stub_entry[m.slot].assign(se, se + kEntry40Size);
  }
}

// At start: the option, the backup when it was just turned on, and the files seeding the slots.
void StartModSaves() {
  const fs::path dir = ModSavesDir();
  if (dir.empty()) return;
  std::error_code ec;
  const fs::path on_mark = dir / ".on";
  const bool was_on = fs::exists(on_mark, ec);
  g_mod_saves_on = REXCVAR_GET(per_mod_saves);
  // Test aid: SVR2011_TEST_PER_MOD_SAVES=0 / 1 overrides the setting.
  if (const char* v = std::getenv("SVR2011_TEST_PER_MOD_SAVES"); v && *v) g_mod_saves_on = *v == '1';
  // (big_roster: the indices from 242 up are in no table SaveData.dat holds - the mods' files are their only save)
  if (svr2011::BigRosterOn() && !g_mod_saves_on) {
    g_mod_saves_on = true;
    REXLOG_INFO("[svr2011] per-mod saves: on - big_roster needs them (per_mod_saves is off in the settings)");
  }
  if (g_mod_saves_on && !was_on) {
    // (turned on: the saves backed up first - the first save then moves the mods' data out)
    const auto stamp = std::chrono::duration_cast<std::chrono::seconds>(
                           std::chrono::system_clock::now().time_since_epoch()).count();
    const fs::path backup = g_game / "SaveBackups" / fmt::format("per_mod_saves_{}", stamp);
    fs::create_directories(backup, ec);
    for (const auto& e : fs::directory_iterator(g_save_file.parent_path(), ec))
      if (e.is_regular_file(ec)) fs::copy_file(e.path(), backup / e.path().filename(), fs::copy_options::overwrite_existing, ec);
    fs::create_directories(dir, ec);
    if (FILE* f = std::fopen(on_mark.string().c_str(), "wb")) std::fclose(f);
    REXLOG_INFO("[svr2011] per-mod saves: turned on - saves backed up to {}; the next save moves the mods' data out",
                backup.string());
  }
  g_mod_saves_fold = !g_mod_saves_on && was_on;
  if (!g_mod_saves_on && !g_mod_saves_fold) return;
  int seeded = 0;
  for (const auto& m : g_mods) {
    if (m.temp) continue;
    ModSave s;
    if (!ReadModSave(m, s)) continue;
    Kept& k = KeptFor(m.slot);
    k.record = s.record, k.profile = s.profile;
    k.take_moves = s.take_moves, k.take_entrance = s.take_entrance;
    // (the file's record names the id the mod had when it was saved: its id of this run - slots move with big_roster)
    if (k.record.size() >= kRecordSize)
      for (uint32_t off : {kOwnId, kOwnId2, kSamePerson}) k.record[off] = uint8_t(m.slot >> 8), k.record[off + 1] = uint8_t(m.slot);
    if (!s.entry.empty()) g_saved_entry[m.slot] = s.entry;
    ++seeded;
  }
  REXLOG_INFO("[svr2011] per-mod saves: {}{} mod file(s) read", g_mod_saves_on ? "on - " : "turned off - folding back; ",
              seeded);
}

// The 40-byte entries from the files: once the slot holds the mod's record again (its stub's entry still there).
// They are in block B, which the loader writes after the load hook (as the title holders, RefsLoaded): the save's
// stub entry came over the mod's own after it was put back. So each one put back (and, after a save is built, the
// one built) is kept, and for ~10 s after it is put and after each save load (EntriesTick) a slot whose entry isn't
// it any more gets it again.
std::map<uint32_t, svrfmt::Bytes> g_entry_put;  // slot -> the mod's entry as put back / as last saved
int g_entry_frames = 0;
constexpr int kEntryWatchFrames = 600;
std::mutex g_entry_mutex;  // (the load hook, the frame tick and the save writer: different threads)

void PutBackEntries(uint8_t* base) {
  for (auto it = g_saved_entry.begin(); it != g_saved_entry.end();) {
    const Mod* m = ModOf(it->first);
    const uint32_t si = m ? svr2011::RosterIndex(base, m->slot) : 512;
    const uint8_t* sr = si < 512 ? base + svr2011::RosterEntry(kRecords, kRecordSize, si) : nullptr;
    if (!sr || std::strncmp(reinterpret_cast<const char*>(sr + kFullName), m->name.c_str(), kNameLen - 1)) {
      ++it;
      continue;
    }
    std::memcpy(base + svr2011::RosterEntry(kEntries40, kEntry40Size, si), it->second.data(), kEntry40Size);
    REXLOG_INFO("[svr2011] per-mod saves: id {} - its saved 40-byte entry put back", it->first);
    {
      std::lock_guard lock(g_entry_mutex);
      g_entry_put[it->first] = it->second;
      g_entry_frames = kEntryWatchFrames;
    }
    it = g_saved_entry.erase(it);
  }
}

// Once a frame while watched (and before a save is built): an entry put back that the late write replaced.
void EntriesTick(uint8_t* base) {
  std::lock_guard lock(g_entry_mutex);
  if (g_entry_frames <= 0) return;
  --g_entry_frames;
  for (const auto& [slot, entry] : g_entry_put) {
    const Mod* m = ModOf(slot);
    const uint32_t si = m ? svr2011::RosterIndex(base, slot) : 512;
    if (si >= 512) continue;
    const uint8_t* sr = base + svr2011::RosterEntry(kRecords, kRecordSize, si);
    uint8_t* se = base + svr2011::RosterEntry(kEntries40, kEntry40Size, si);
    if (std::strncmp(reinterpret_cast<const char*>(sr + kFullName), m->name.c_str(), kNameLen - 1) ||
        !std::memcmp(se, entry.data(), kEntry40Size))
      continue;
    std::memcpy(se, entry.data(), kEntry40Size);
    if (FirstTime(fmt::format("entry again {}", slot)))
      REXLOG_INFO("[svr2011] per-mod saves: id {} - its 40-byte entry put back again after the save's late write", slot);
  }
}

// Key refs (per_mod_saves): the save's other fields that name a superstar by id (step 0's map, docs/
// UNLIMITED_MOD_SLOTS.md) hold no mod's id in the file. While the save is built each one that holds a mod gets a
// stand-in (the mod's base superstar, else 0x200 = nobody) and Saves\.mods\refs.bin keeps (field, mod folder,
// stand-in); after a load each field that still holds its stand-in gets the mod's id back - a mod that's gone keeps
// the stand-in. Offsets are from the save image (*0x82E407B4); u16 ids, big-endian.
constexpr char kRefsMagic[8] = {'S', 'V', 'R', 'M', 'R', 'E', 'F', 'S'};
constexpr uint32_t kNobody = 0x200;

// Every u16 id field (save image offsets).
std::vector<uint32_t> IdFields() {
  std::vector<uint32_t> f;
  for (uint32_t t = 0; t < 70; ++t)  // teams / stables: 70 x 270 B, members at +2 (count at +0)
    for (uint32_t k = 0; k < 5; ++k) f.push_back(0xF5C8 + t * 270 + 2 + k * 2);
  for (uint32_t k = 0; k < 28; ++k) f.push_back(0x7CD70 + k * 2);  // title holders: 14 titles x 2
  constexpr uint32_t P = 0x364B4;
  for (uint32_t c = P + 14942; c + 88 <= P + 20808; c += 88)  // Universe cards: 16 B header, 6 people x 12 B
    for (uint32_t k = 0; k < 6; ++k) f.push_back(c + 16 + k * 12);
  for (uint32_t k = 0; k < 240; ++k) f.push_back(P + 20808 + k * 12), f.push_back(P + 20808 + k * 12 + 2);  // the list
  return f;
}

// A field's kind for the log: "title 4.0" (title 4's first holder), "team 7", "card 17.1", "list 3".
std::string RefKind(uint32_t off) {
  constexpr uint32_t P = 0x364B4;
  if (off >= 0x7CD70 && off < 0x7CD70 + 56) return fmt::format("title {}.{}", (off - 0x7CD70) / 4, (off - 0x7CD70) / 2 % 2);
  if (off >= 0xF5C8 && off < 0xF5C8 + 70 * 270) return fmt::format("team {}", (off - 0xF5C8) / 270);
  if (off >= P + 14942 && off < P + 20808) return fmt::format("card {}.{}", (off - P - 14942) / 88, (off - P - 14942) % 88 / 12 - 1);
  if (off >= P + 20808 && off < P + 20808 + 240 * 12) return fmt::format("list {}", (off - P - 20808) / 12);
  return "field";
}

struct Ref {
  uint32_t off;
  std::string folder;
  uint16_t stub;
};
// SaveData.dat holds the image after a header: block A (image offsets below 0x3C15C) at +0x1C, block B at +0x18.
uint32_t SaveFileShift(uint32_t off) { return off < 0x3C15C ? 0x1C : 0x18; }
// The load's fields watched for the loader's late write (RefsTick).
struct RefWait {
  uint32_t off;
  uint16_t slot, stub;
  bool done;
};
std::mutex g_refs_mutex;
std::vector<RefWait> g_refs_wait;
int g_refs_wait_frames = 0;
constexpr int kRefsWaitFrames = 600;  // (~10 s; the late write came within the first frames in the test)
std::atomic<bool> g_refs_building{false};  // (the save being built: its fields hold the stand-ins on purpose)
std::vector<std::pair<uint32_t, uint16_t>> g_refs_live;  // (field, the mod's id) while the save is built
svrfmt::Bytes g_refs_written;

fs::path RefsFile() { return ModSavesDir() / "refs.bin"; }

svrfmt::Bytes RefsBytes(const std::vector<Ref>& refs) {
  std::vector<std::string> folders;
  svrfmt::Bytes body;
  Put32(body, uint32_t(refs.size()));
  for (const Ref& r : refs) {
    auto it = std::find(folders.begin(), folders.end(), r.folder);
    if (it == folders.end()) it = folders.insert(folders.end(), r.folder);
    Put32(body, r.off);
    body.push_back(uint8_t((it - folders.begin()) >> 8)), body.push_back(uint8_t(it - folders.begin()));
    body.push_back(uint8_t(r.stub >> 8)), body.push_back(uint8_t(r.stub));
  }
  svrfmt::Bytes names;
  names.push_back(uint8_t(folders.size() >> 8)), names.push_back(uint8_t(folders.size()));
  for (const auto& s : folders) PutStr(names, s);
  names.insert(names.end(), body.begin(), body.end());
  svrfmt::Bytes o(kRefsMagic, kRefsMagic + 8);
  Put32(o, 1);
  Put32(o, Crc32(names.data(), names.size()));
  o.insert(o.end(), names.begin(), names.end());
  return o;
}

bool ReadRefs(const fs::path& file, std::vector<Ref>& refs) {
  svrfmt::Bytes d;
  if (!svrfmt::ReadFile(file.string(), d) || d.size() < 18 || std::memcmp(d.data(), kRefsMagic, 8) ||
      Rd32(d.data() + 8) != 1 || Crc32(d.data() + 16, d.size() - 16) != Rd32(d.data() + 12))
    return false;
  size_t at = 16;
  std::vector<std::string> folders(Rd16(d.data() + at));
  at += 2;
  for (auto& s : folders) {
    if (at + 2 > d.size()) return false;
    const size_t n = Rd16(d.data() + at);
    if (at + 2 + n > d.size()) return false;
    s.assign(reinterpret_cast<const char*>(d.data() + at + 2), n), at += 2 + n;
  }
  if (at + 4 > d.size()) return false;
  const uint32_t n = Rd32(d.data() + at);
  at += 4;
  if (d.size() - at < size_t(n) * 8) return false;
  for (uint32_t k = 0; k < n; ++k, at += 8) {
    const uint32_t fi = Rd16(d.data() + at + 4);
    if (fi >= folders.size()) return false;
    refs.push_back({Rd32(d.data() + at), folders[fi], uint16_t(Rd16(d.data() + at + 6))});
  }
  return true;
}

// A stand-in for a mod's id in the file: its base superstar when that is a stock one, else nobody.
uint16_t RefStub(const Mod& m) { return m.base && m.base < 322 && !ModOf(m.base) ? uint16_t(m.base) : uint16_t(kNobody); }

void WriteRefs(const std::vector<Ref>& refs) {
  const svrfmt::Bytes f = RefsBytes(refs);
  if (f == g_refs_written) return;
  std::error_code ec;
  fs::create_directories(ModSavesDir(), ec);
  const fs::path to = RefsFile(), part = fs::path(to).concat(".tmp"), bak = fs::path(to).concat(".bak");
  if (FILE* o = std::fopen(part.string().c_str(), "wb")) {
    const bool ok = std::fwrite(f.data(), 1, f.size(), o) == f.size();
    std::fclose(o);
    if (ok && fs::exists(to, ec)) fs::copy_file(to, bak, fs::copy_options::overwrite_existing, ec);  // (the last one)
    if (ok) fs::rename(part, to, ec);
    if (ok && !ec) {
      g_refs_written = f;
      REXLOG_INFO("[svr2011] per-mod saves: refs.bin written - {} field(s) name a mod", refs.size());
      return;
    }
  }
  REXLOG_WARN("[svr2011] per-mod saves: refs.bin could not be written");
}

// Around the save writer: the fields' mod ids out (saving: stand-ins in, refs.bin written), then back.
void RefsForSave(uint8_t* base, bool saving) {
  const uint32_t save = Rd32(base + 0x82E407B4);
  if (!save) return;
  if (!saving) {
    for (const auto& [off, id] : g_refs_live) svrfmt::Wr16(base + save + off, uint16_t(id));
    g_refs_live.clear();
    return;
  }
  std::vector<Ref> refs;
  for (const uint32_t off : IdFields()) {
    const uint32_t id = Rd16(base + save + off);
    const Mod* m = id < kNobody ? ModOf(id) : nullptr;
    if (!m || m->temp) continue;  // (a fetched mod: OnlineTempForSave)
    const uint16_t stub = RefStub(*m);
    refs.push_back({off, m->folder, stub});
    g_refs_live.emplace_back(off, uint16_t(id));
    svrfmt::Wr16(base + save + off, stub);
  }
  WriteRefs(refs);
}

// After a load: each field still holding its stand-in gets its mod's id back (the mod installed).
void RefsLoaded(uint8_t* base) {
  const uint32_t save = Rd32(base + 0x82E407B4);
  std::vector<Ref> refs;
  if (!save || ModSavesDir().empty() || !ReadRefs(RefsFile(), refs)) return;
  // (the file's own value of each field: the loader writes block B - the title holders among it - into the image
  // after this hook, so the image there still holds the new Universe's champions; report 4d3d59)
  svrfmt::Bytes file;
  const bool have_file = !g_save_file.empty() && svrfmt::ReadFile(g_save_file.string(), file);
  int back = 0, gone = 0, changed = 0, waiting = 0;
  std::lock_guard lock(g_refs_mutex);
  g_refs_wait.clear();
  for (const Ref& r : refs) {
    const Mod* m = nullptr;
    for (const auto& x : g_mods)
      if (!x.temp && x.folder == r.folder) m = &x;
    const uint32_t now = Rd16(base + save + r.off), at = r.off + SaveFileShift(r.off);
    const uint32_t saved = have_file && at + 2 <= file.size() ? Rd16(file.data() + at) : now;
    if (saved != r.stub || !m) {  // (named: a report says which fields lost their mod)
      if (saved != r.stub) ++changed;  // (the save was written without this refs.bin - another copy of SaveData.dat)
      else ++gone;
      REXLOG_INFO("[svr2011] per-mod saves: refs.bin - {} {:05X} ({}) not given back: {}, stand-in {}, the save holds {}",
                  RefKind(r.off), r.off, r.folder, saved != r.stub ? "no longer the stand-in" : "mod not installed",
                  r.stub, saved);
      continue;
    }
    if (now == r.stub) svrfmt::Wr16(base + save + r.off, uint16_t(m->slot)), ++back;
    else ++waiting;
    g_refs_wait.push_back({r.off, uint16_t(m->slot), r.stub, now == r.stub});
  }
  g_refs_wait_frames = g_refs_wait.empty() ? 0 : kRefsWaitFrames;
  REXLOG_INFO("[svr2011] per-mod saves: refs.bin - {} field(s) given their mod back, {} after the save's late write, {} "
              "mod(s) not installed (stand-in kept), {} field(s) no longer the stand-in",
              back, waiting, gone, changed);
}

// Once a frame: the fields the load gave back (or will) are watched for a while - the loader's late write of block B
// puts the file's stand-ins in after the load hook; each field holding its stand-in again gets the mod's id.
void RefsTick(uint8_t* base) {
  std::lock_guard lock(g_refs_mutex);
  if (!g_refs_wait_frames || g_refs_building) return;
  const uint32_t save = Rd32(base + 0x82E407B4);
  if (!save) return;
  int now_back = 0;
  for (RefWait& w : g_refs_wait)
    if (Rd16(base + save + w.off) == w.stub) {
      svrfmt::Wr16(base + save + w.off, w.slot);
      if (!w.done) {
        w.done = true;
        ++now_back;
        REXLOG_INFO("[svr2011] per-mod saves: refs.bin - {} {:05X} given id {} after the save's late write", RefKind(w.off),
                    w.off, w.slot);
      }
    }
  if (--g_refs_wait_frames == 0) {
    int left = 0;
    for (const RefWait& w : g_refs_wait) left += !w.done;
    if (left) REXLOG_WARN("[svr2011] per-mod saves: refs.bin - {} field(s) never held their stand-in after the load", left);
    g_refs_wait.clear();
  }
  (void)now_back;
}

// Before a save is built: the watch once more (a late write since the last frame), then still while it's built.
void RefsBeforeSave(uint8_t* base) {
  RefsTick(base);
  EntriesTick(base);
  g_refs_building = true;
}
}  // namespace

namespace svr2011 {

// Around the save writer (superstar_threads.cpp's sub_827235D8 hook): the mods' bytes out to their files and the
// stubs in (saving), then back (after).
void PerModSavesForSave(uint8_t* base, bool saving) {
  if (!g_mod_saves_on) svr2011::UniverseModIdsForSave(base, saving);  // (the save's mod ids while their mods are away)
  if (!g_mod_saves_on) {
    if (!saving && g_mod_saves_fold) {  // (turned off: this save holds the mods' data again)
      std::error_code ec;
      fs::remove(ModSavesDir() / ".on", ec);
      g_mod_saves_fold = false;
      REXLOG_INFO("[svr2011] per-mod saves: off - the mods' data is back in the save (their files kept)");
    }
    return;
  }
  if (saving) RefsBeforeSave(base);
  for (const auto& m : g_mods) {
    if (m.temp) continue;  // (a fetched mod: OnlineTempForSave)
    const uint32_t si = svr2011::RosterIndex(base, m.slot);
    const auto sr_stub = g_stub_record.find(m.slot);
    if (si >= 512 || sr_stub == g_stub_record.end()) continue;
    const svrfmt::Bytes* sp_stub = nullptr;
    for (const auto& b : g_blank)
      if (b.first == m.slot) {
        sp_stub = &b.second;
        break;
      }
    if (!sp_stub) continue;
    uint8_t* sr = base + svr2011::RosterEntry(kRecords, kRecordSize, si);
    uint8_t* sp = base + svr2011::RosterEntry(kProfiles, kProfileSize, si);
    uint8_t* se = base + svr2011::RosterEntry(kEntries40, kEntry40Size, si);
    if (saving) {
      if (std::strncmp(reinterpret_cast<const char*>(sr + kFullName), m.name.c_str(), kNameLen - 1)) continue;
      ModSave s{svrfmt::Bytes(sr, sr + kRecordSize), svrfmt::Bytes(sp, sp + kProfileSize),
                svrfmt::Bytes(se, se + kEntry40Size)};
      if (std::vector<uint8_t> own(kProfileSize); OwnProfile(base, m, own.data())) {
        s.own = OwnHash(own.data()), s.has_own = true;
        s.own_moves = OwnHashMoves(own.data()), s.own_entrance = OwnHashEntrance(own.data()), s.has_parts = true;
      }
      WriteModSave(m, s);
      {
        std::lock_guard lock(g_entry_mutex);
        g_entry_put[m.slot] = s.entry;  // (EntriesTick: the entry this save holds for the mod, in its file)
      }
      std::memcpy(sr, sr_stub->second.data(), kRecordSize);
      std::memcpy(sp, sp_stub->data(), kProfileSize);
      if (const auto e = g_stub_entry.find(m.slot); e != g_stub_entry.end()) std::memcpy(se, e->second.data(), kEntry40Size);
      g_live_while_saving[m.slot] = std::move(s);
    } else if (const auto it = g_live_while_saving.find(m.slot); it != g_live_while_saving.end()) {
      std::memcpy(sr, it->second.record.data(), kRecordSize);
      std::memcpy(sp, it->second.profile.data(), kProfileSize);
      std::memcpy(se, it->second.entry.data(), kEntry40Size);
    }
  }
  if (saving && !g_live_while_saving.empty())
    REXLOG_INFO("[svr2011] per-mod saves: the save is built with {} mod slot(s) as stubs", g_live_while_saving.size());
  if (!saving) g_live_while_saving.clear();
  RefsForSave(base, saving);  // (teams, titles, Universe cards and list: key refs)
  if (!saving) g_refs_building = false;
}

// After a save is loaded (the sub_8257A218 hook): its fields' mods back from refs.bin - also once while folding back.
void PerModSavesLoaded(uint8_t* base) {
  if (g_mod_saves_on || g_mod_saves_fold) RefsLoaded(base);
  std::lock_guard lock(g_entry_mutex);
  if (!g_entry_put.empty()) g_entry_frames = kEntryWatchFrames;  // (the late write of this load: EntriesTick)
}

void PerModSavesTick(uint8_t* base) {
  RefsTick(base);
  if (!g_refs_building) EntriesTick(base);
}

}  // namespace svr2011

namespace svr2011 {

void CopySuperstarMovies(const std::filesystem::path& movies) {
  if (svr2011::NoMods()) return;  // (Start Without Mods: no_mods.h)
  std::error_code ec;
  const fs::path dir = rex::filesystem::GetExecutableFolder() / "Mods" / "Superstars";
  for (const auto& e : fs::directory_iterator(dir, ec)) {
    if (!svr2011::IsModOn(e)) continue;
    const std::string folder = e.path().filename().string();
    std::string name = folder, movie;
    if (FILE* t = std::fopen((e.path() / "manifest.txt").string().c_str(), "rb")) {
      char line[512];
      while (std::fgets(line, sizeof line, t)) {
        std::string l = line;
        while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
        if (l.rfind("name=", 0) == 0) name = l.substr(5);
        if (l.rfind("movie=", 0) == 0) movie = l.substr(6);
      }
      std::fclose(t);
    }
    const std::string mp4 = !movie.empty() && fs::path(movie).extension() == ".mp4" ? movie : std::string();
    if (!mp4.empty()) movie = fs::path(movie).replace_extension(".bik").string();
    if (!movie.empty() && fs::path(movie).extension() == ".bik" && fs::exists(e.path() / movie, ec))
      CopyIfChanged(e.path() / movie, movies / (MovieName(name, folder) + ".bik"));  // (an .mp4's: its .bik fallback)
    // (an .mp4: its stub and probe now, before the mount - hd_movies.h)
    if (!mp4.empty() && fs::exists(e.path() / mp4, ec))
      svr2011::PrepareHdMovie(movies, MovieName(name, folder) + ".bik", e.path() / mp4);
  }
}

void InstallSuperstarMods(rex::memory::Memory* memory, rex::filesystem::VirtualFileSystem* vfs) {
  g_memory = memory;
  // test aid (SVR2011_TEST_PRO_LOG): log when a mod slot's entrance number
  // changes in the CHAR/PRO table (who overwrites a mod's profile, and when)
  if (std::getenv("SVR2011_TEST_PRO_LOG"))
    std::thread([memory] {
      rex::thread::set_current_thread_name("pro log");
      std::vector<uint32_t> last(64, 0xFFFFFFFF);
      for (;;) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        uint8_t* base = memory->virtual_membase();
        for (size_t i = 0; i < g_mods.size() && i < last.size(); ++i) {
          const uint32_t si = svr2011::RosterIndex(base, g_mods[i].slot);
          if (si >= 512) continue;
          const uint32_t e = Rd16(base + svr2011::RosterEntry(kProfiles, kProfileSize, si) + kEntrance + 0x14);
          if (e != last[i]) {
            REXLOG_INFO("[svr2011] superstar mods: watch: id {} entrance {} -> {}", g_mods[i].slot, last[i], e);
            last[i] = e;
          }
        }
      }
    }).detach();
  g_game = rex::filesystem::GetExecutableFolder();
  LoadMods();
  {
    // (test aid SVR2011_TEST_HIGH_INDEX, big_roster on: mods with record indices from 242 up)
    std::vector<uint32_t> ids;
    for (const auto& m : g_mods) ids.push_back(m.slot);
    svr2011::BigRosterTestMove(memory->virtual_membase(), ids.data(), int(ids.size()));
  }
  StartModSaves();
  LoadAttireMods();
  // the attires' COS pairs and names (string ids kAttireNameIds + mod * 4 + attire)
  uint8_t* b = memory->virtual_membase();
  for (size_t i = 0; i < g_mods.size(); ++i) {
    Mod& m = g_mods[i];
    if (m.attires < 2) continue;
    m.attire_pairs = memory->SystemHeapAlloc(32);
    for (uint32_t a = 0; a < 4; ++a) {
      uint32_t name = 9;  // ORIGINAL ATTIRE
      if (a) {
        const std::string text = m.attire_names[a].empty() ? "ATTIRE " + std::to_string(a + 1) : m.attire_names[a];
        const uint32_t at = memory->SystemHeapAlloc(uint32_t(text.size() + 1));
        std::memcpy(b + at, text.c_str(), text.size() + 1);
        name = kAttireNameIds + uint32_t(i) * 4 + a;
        g_attire_names.push_back({name, at});
      }
      Wr32(b + m.attire_pairs + a * 8, name);
      Wr32(b + m.attire_pairs + a * 8 + 4, 0xFFFFFFFFu);
    }
    REXLOG_INFO("[svr2011] superstar mods: {}: {} attires", m.name, m.attires);
  }
  // attire mods' pairs: their names (string ids kAttireModNameIds + k), always available
  for (size_t k = 0; k < g_attire_mods.size(); ++k) {
    const AttireMod& a = g_attire_mods[k];
    uint32_t& pairs = g_attire_pairs[a.id];
    if (!pairs) {
      pairs = memory->SystemHeapAlloc(32);
      for (uint32_t i = 0; i < 4; ++i) Wr32(b + pairs + i * 8, 9), Wr32(b + pairs + i * 8 + 4, 0xFFFFFFFFu);
    }
    const std::string text = a.name.empty() ? "ATTIRE " + std::to_string(a.attire + 1) : a.name;
    const uint32_t at = memory->SystemHeapAlloc(uint32_t(text.size() + 1));
    std::memcpy(b + at, text.c_str(), text.size() + 1);
    const uint32_t name = kAttireModNameIds + uint32_t(k);
    g_attire_names.push_back({name, at});
    Wr32(b + pairs + a.attire * 8, name);
  }
  LoadStaffMods();  // (the referee / ring announcer models arenas bring: into the overlay before its mount)
  // Superstar Threads: the mods whose model is their base's, listed (superstar_threads.h)
  {
    std::vector<svr2011::ThreadsMod> tm;
    for (const auto& m : g_mods)
      if (!m.temp) tm.push_back({m.slot, m.base, m.folder, m.dir / "ch.pac"});
    if (svr2011::BuildThreadsOverlay(memory, g_game, g_game / "Mods" / "SuperstarOverlay", tm))
      g_extra_mounts.push_back("smods:\\threads.pac");
  }
  // The overlay files as smods:\<file>: a device of their own, made after they
  // are written (a host device lists its folder once, so GAME: would not see
  // the files made this run).
  if ((!g_mods.empty() || !g_extra_mounts.empty()) && vfs) {
    auto device = std::make_unique<rex::filesystem::HostPathDevice>("\\SUPERSTARMODS",
                                                                    g_game / "Mods" / "SuperstarOverlay", true);
    if (!device->Initialize() || !vfs->RegisterDevice(std::move(device)) ||
        !vfs->RegisterSymbolicLink("smods:", "\\SUPERSTARMODS")) {
      REXLOG_WARN("[svr2011] superstar mods: could not mount Mods/SuperstarOverlay");
      g_mods.clear();
    }
  }
  if (!g_mods.empty()) LoadBadges();
  REXLOG_INFO("[svr2011] superstar mods: {}", g_mods.size());
}

std::vector<uint32_t> SuperstarModIds(bool with_online) {
  std::vector<uint32_t> ids;
  for (const auto& m : g_mods)
    if (with_online || !m.temp) ids.push_back(m.slot);
  return ids;
}

void OnlineTempForSave(uint8_t* base, bool saving) {
  std::lock_guard<std::recursive_mutex> apply_lock(g_apply_mutex);  // (shared with the other thread: g_apply_mutex)
  // (the bytes to put back: the save image about to be rebuilt - the last one loaded or written, which never has a
  // fetched mod in it; the boot's save load doesn't come through sub_8257A218's hook)
  if (saving) TempFromSave(base);
  // Test aid: SVR2011_TEST_NO_TEMP_BLANK=1 - the fetched mods go into the save as they are (the check's control)
  static const bool off = std::getenv("SVR2011_TEST_NO_TEMP_BLANK") != nullptr;
  if (off) {
    if (saving) REXLOG_WARN("[svr2011] superstar mods: test - the save is built WITH the fetched mods");
    return;
  }
  for (const auto& [id, saved] : g_temp_saved) {
    const uint32_t si = svr2011::RosterIndex(base, id);
    if (si >= 512) continue;
    uint8_t* r = base + svr2011::RosterEntry(kRecords, kRecordSize, si);
    uint8_t* p = base + svr2011::RosterEntry(kProfiles, kProfileSize, si);
    if (saving) {
      std::vector<uint8_t> live(r, r + kRecordSize);
      live.insert(live.end(), p, p + kProfileSize);
      g_temp_live[id] = std::move(live);
      std::memcpy(r, saved.data(), kRecordSize), std::memcpy(p, saved.data() + kRecordSize, kProfileSize);
    } else if (const auto it = g_temp_live.find(id); it != g_temp_live.end()) {
      std::memcpy(r, it->second.data(), kRecordSize), std::memcpy(p, it->second.data() + kRecordSize, kProfileSize);
    }
  }
  if (saving && !g_temp_saved.empty())
    REXLOG_INFO("[svr2011] superstar mods: the save is built without the {} fetched mod(s)", g_temp_saved.size());
  if (!saving) g_temp_live.clear();
}

void SetSuperstarModsSaves(const fs::path& saves) { g_save_file = saves / "SaveData.dat"; }

bool IsOnlineTempSuperstar(uint32_t id) {
  const Mod* m = ModOf(id);
  return m && m->temp;
}

std::vector<SuperstarModEntrance> SuperstarModEntrances() {
  std::vector<SuperstarModEntrance> out;
  for (const auto& m : g_mods) {
    if (m.temp) continue;
    SuperstarModEntrance e{m.slot, m.name.empty() ? m.folder : m.name, {}, m.base};
    for (int n : {m.entrance, m.attire_entrance[0], m.attire_entrance[1], m.attire_entrance[2], m.attire_entrance[3]})
      if (n > 0 && std::find(e.numbers.begin(), e.numbers.end(), n) == e.numbers.end()) e.numbers.push_back(n);
    if (!e.numbers.empty()) out.push_back(std::move(e));
  }
  return out;
}

bool IsSuperstarMod(uint32_t id) { return ModOf(id) != nullptr; }
std::string SuperstarModFolder(uint32_t id) {
  const Mod* m = ModOf(id);
  return m ? m->folder : std::string();
}
void SuperstarModHandovers(uint8_t* base) { RedoHandovers(base, false); }
std::string SuperstarModLoading(uint32_t id) {
  const Mod* m = ModOf(id);
  if (!m) return {};
  std::error_code ec;
  const fs::path p = m->loading.empty() ? m->dir / "load.dds" : m->loading;
  return fs::is_regular_file(p, ec) ? p.string() : std::string();
}
uint32_t SuperstarModBase(uint32_t id) {
  const Mod* m = ModOf(id);
  return m ? m->base : 0;
}
bool SuperstarModMediaOf(uint32_t id, SuperstarModMedia* out) {
  const Mod* m = ModOf(id);
  if (!m || !out) return false;
  out->song = m->song, out->movie = m->movie, out->theme_file = m->theme_file, out->movie_file = m->movie_file;
  return true;
}
uint32_t SuperstarModIdOf(const std::string& folder) {
  for (const auto& m : g_mods)
    if (!m.temp && m.folder == folder) return m.slot;
  return 0;
}
fs::path SuperstarModsSavesDir() { return g_save_file.empty() ? fs::path() : g_save_file.parent_path(); }

void AddOverlayMount(const std::string& file) { g_extra_mounts.push_back("smods:\\" + file); }

// Attire mods replacing an attire the game's own pac has: the game finds the
// first entry with a name, its own, so a mounted guest pac isn't used. The
// mod's model goes into an overlay copy of the game's pac instead, as a move
// pack's pacentry (move_packs.cpp): one generated pack per such mod.
void PrepareAttirePacks(const fs::path& game, const fs::path& dlc_root) {
  g_attire_dlc = dlc_root;
  std::error_code ec;
  const fs::path dir = game / "Mods" / "Attires", out = game / "Mods" / "SuperstarOverlay" / "attirepacks";
  std::set<std::string> keep;
  std::vector<fs::path> folders;
  for (const auto& e : fs::directory_iterator(dir, ec))
    if (svr2011::IsModOn(e) && fs::exists(e.path() / "manifest.txt", ec))
      folders.push_back(e.path());
  std::sort(folders.begin(), folders.end());
  std::set<std::pair<uint32_t, uint32_t>> taken;
  for (const auto& f : folders) {
    std::string type, which, model = "attire.pac";
    uint32_t id = 0;
    if (FILE* t = std::fopen((f / "manifest.txt").string().c_str(), "rb")) {
      char line[512];
      while (std::fgets(line, sizeof line, t)) {
        std::string l(line);
        while (!l.empty() && (l.back() == '\n' || l.back() == '\r' || l.back() == ' ')) l.pop_back();
        const size_t eq = l.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = l.substr(0, eq), v = l.substr(eq + 1);
        if (k == "type") type = v;
        else if (k == "superstar") id = uint32_t(std::atoi(v.c_str()));
        else if (k == "attire") which = v;
        else if (k == "model") model = v;
      }
      std::fclose(t);
    }
    const int n = std::atoi(which.c_str());
    if (type != "attire" || ((id < 100 || id > 321) && !DlcSuperstar(id)) || n < 1 || n > 4) continue;
    const uint32_t a = uint32_t(n - 1);
    char stock[32];
    std::snprintf(stock, sizeof stock, "ch%03u.pac", id);
    // the pac with that attire: the game's (pac list name ch\chNNN.pac), else a DLC package's (dlc\ch\ch<id>_dlcNN.pac:
    // move_packs' DLC copies - the package's catalogs say where the game reads it, a guest pac's same name loses)
    std::string target;
    if (id >= 100 && (AttireMask(game / "pac" / "ch" / stock, id) >> a & 1))
      target = std::string("ch\\") + stock;
    else
      for (const auto& p : DlcCharacterPacs())
        if (p.first == id && (AttireMask(p.second, id) >> a & 1)) {
          target = "dlc\\ch\\" + p.second.filename().string();
          for (auto& c : target) c = char(std::tolower(static_cast<unsigned char>(c)));
          break;
        }
    if (target.empty()) continue;  // (a new attire: mounted as a guest pac, LoadAttireMods)
    if (!fs::exists(f / model, ec)) continue;  // (no model: an entrance only, LoadAttireMods)
    if (!taken.insert({id, a}).second) continue;
    const fs::path pd = out / f.filename();
    keep.insert(f.filename().string());
    char name[16];
    std::snprintf(name, sizeof name, "%06u%u2", id, a);
    const std::string line = "pacentry " + target + " EMD " + name + " entry.bin\n";
    {  // (up to date: the same mod files and the same target - a DLC installed or gone since changes it)
      std::ifstream was(pd / "pack.txt", std::ios::binary);
      const std::string had((std::istreambuf_iterator<char>(was)), std::istreambuf_iterator<char>());
      if (had == line && Current(pd / "pack.txt", {f / model, f / "manifest.txt"})) continue;
    }
    svrfmt::Bytes d;
    svrfmt::Epac e;
    std::string notes;
    if (!svrfmt::ReadFile((f / model).string(), d) || !FitModelBudget(d, notes) || !svrfmt::EpacRead(d, e)) {
      REXLOG_WARN("[svr2011] attire mods: {}: {} is not a usable character model pac{}", f.filename().string(), model,
                  notes.empty() ? "" : " (over the match's vertex budget:" + notes + ")");
      continue;
    }
    const svrfmt::EpacEntry* first = nullptr;
    for (const auto& g : e.groups)
      if (g.type == "EMD ")
        for (const auto& en : g.entries)
          if (en.name.size() >= 8 && en.name[7] == '2' && (!first || en.name[6] < first->name[6])) first = &en;
    if (!first) continue;
    fs::create_directories(pd, ec);
    if (!svrfmt::WriteFile((pd / "entry.bin").string(), svrfmt::Unpack(first->data)) ||
        !svrfmt::WriteFile((pd / "pack.txt").string(), svrfmt::Bytes(line.begin(), line.end())))
      continue;
    MarkCurrent(pd / "pack.txt", {f / model, f / "manifest.txt"});
    REXLOG_INFO("[svr2011] attire mods: {}: {} attire {} through the pac overlay ({})", f.filename().string(), target, n,
                name);
  }
  for (const auto& e : fs::directory_iterator(out, ec))  // (packs of mods gone or switched off)
    if (e.is_directory(ec) && !keep.count(e.path().filename().string())) fs::remove_all(e.path(), ec);
}

// ---- Stock looks (stock_looks.h, suggestion 0df1ea): Mods\StockLooks\looks.txt -> a generated pack per look,
// Mods\SuperstarOverlay\stocklooks\<look id>\ (pack.txt: one pacentry line replacing the attire's model entry,
// entry.bin), merged by the move packs as the attire mods' are. Built again only when its stamp changes: the line
// (look.txt), the game's chNNN.pac and the edit pacs, the builder's format. A look on an attire an attire mod
// already replaces, a stock superstar's attire the game's pac doesn't have (DLC ones: not yet), a broken line or
// part, or a model over the match's vertex budget: left out with one log line. Saves are not touched.
std::vector<std::string> g_stock_look_ids;  // (the looks in use, for the online mod set: StockLookIds)

void PrepareStockLooks(const fs::path& game) {
  namespace sl = svr2011::stock_looks;
  g_stock_look_ids.clear();
  std::error_code ec;
  const fs::path file = game / "Mods" / "StockLooks" / "looks.txt", out = game / "Mods" / "SuperstarOverlay" / "stocklooks";
  const fs::path pac_dir = game / "pac";
  std::set<std::string> keep, taken;
  // (the attires the attire mods replace: their generated packs' pacentry lines)
  for (const auto& e : fs::directory_iterator(game / "Mods" / "SuperstarOverlay" / "attirepacks", ec)) {
    std::ifstream p(e.path() / "pack.txt");
    std::string w0, pac, grp, name;
    if (p >> w0 >> pac >> grp >> name && w0 == "pacentry") taken.insert(LowerAscii(pac) + " " + name);
  }
  std::set<std::pair<uint32_t, uint32_t>> done;
  for (const auto& l : (fs::exists(file, ec) && !NoMods()) ? sl::ReadLooks(file) : std::vector<sl::Look>{}) {
    const std::string id = sl::LookId(l);
    char stock[32], name[16];
    std::snprintf(stock, sizeof stock, "ch%03u.pac", l.superstar);
    std::snprintf(name, sizeof name, "%06u%u2", l.superstar, l.attire - 1);
    const std::string target = std::string("ch\\") + stock;
    const fs::path src = pac_dir / "ch" / stock;
    if (!done.insert({l.superstar, l.attire}).second) {
      REXLOG_WARN("[svr2011] stock looks: line {}: superstar {} attire {} has a look already (an earlier line) - left out",
                  l.line_no, l.superstar, l.attire);
      continue;
    }
    if (taken.count(LowerAscii(target) + " " + name)) {
      REXLOG_WARN("[svr2011] stock looks: line {}: superstar {} attire {} is replaced by an attire mod - left out",
                  l.line_no, l.superstar, l.attire);
      continue;
    }
    if (!fs::exists(src, ec) || !(AttireMask(src, l.superstar) >> (l.attire - 1) & 1)) {
      REXLOG_WARN("[svr2011] stock looks: line {}: the game's {} has no attire {} - left out", l.line_no, stock, l.attire);
      continue;
    }
    const fs::path pd = out / id;
    fs::create_directories(pd, ec);
    {  // (the line and the format, written only when they change: the stamp sees its date)
      const std::string want = "format " + std::to_string(sl::kFormat) + "\n" + l.line + "\n";
      std::ifstream was(pd / "look.txt", std::ios::binary);
      const std::string had((std::istreambuf_iterator<char>(was)), std::istreambuf_iterator<char>());
      was.close();
      if (had != want) svrfmt::WriteFile((pd / "look.txt").string(), svrfmt::Bytes(want.begin(), want.end()));
    }
    std::vector<fs::path> srcs = sl::LookSources(pac_dir, l);
    srcs.push_back(src), srcs.push_back(pd / "look.txt");
    keep.insert(id);
    if (Current(pd / "pack.txt", srcs)) {
      g_stock_look_ids.push_back(id);
      REXLOG_INFO("[svr2011] stock looks: {} up to date", id);
      continue;
    }
    fs::remove(pd / "pack.txt", ec);
    svrfmt::Bytes d, built;
    svrfmt::Epac e;
    const svrfmt::EpacEntry* en = nullptr;
    if (svrfmt::ReadFile(src.string(), d) && svrfmt::EpacRead(d, e))
      for (const auto& g : e.groups)
        for (const auto& x : g.entries)
          if (g.type == "EMD " && x.name.substr(0, 8) == name) en = &x;
    std::string why;
    if (!en) why = std::string("no EMD ") + name + " in " + stock;
    else if (!sl::BuildLook(pac_dir, svrfmt::Unpack(en->data), l, built, why)) {
    } else if (const uint32_t pages = EntryPages(built); pages > svr2011::ModelPageLimit())
      why = "over the match's vertex budget (" + std::to_string(pages) + " pages, " +
            std::to_string(svr2011::ModelPageLimit()) + " at most)";
    if (!why.empty()) {
      REXLOG_WARN("[svr2011] stock looks: line {} left out: {} ({})", l.line_no, why, l.line);
      keep.erase(id);
      continue;
    }
    const std::string line = "pacentry " + target + " EMD " + name + " entry.bin\n";
    if (!svrfmt::WriteFile((pd / "entry.bin").string(), built) ||
        !svrfmt::WriteFile((pd / "pack.txt").string(), svrfmt::Bytes(line.begin(), line.end()))) {
      REXLOG_WARN("[svr2011] stock looks: line {}: could not write {}", l.line_no, pd.string());
      keep.erase(id);
      continue;
    }
    MarkCurrent(pd / "pack.txt", srcs);
    g_stock_look_ids.push_back(id);
    REXLOG_INFO("[svr2011] stock looks: {}: {} attire {} through the pac overlay ({})", id, target, l.attire, name);
  }
  for (const auto& e : fs::directory_iterator(out, ec))  // (looks gone or changed: their packs)
    if (e.is_directory(ec) && !keep.count(e.path().filename().string())) fs::remove_all(e.path(), ec);
}

std::vector<std::string> StockLookIds() { return g_stock_look_ids; }

uint32_t SuperstarModString(uint32_t id) {
  for (const auto& n : g_attire_names)
    if (n.first == id) return n.second;
  return 0;
}

}  // namespace svr2011

// Test aid: SVR2011_TEST_MOVE_LOG=<id>,<id>,... logs (once per key and
// result) each motion lookup of those move ids - sub_823941F8(banks, id, x,
// y, out index): key id<<16 | x<<8 | y, 0 when no loaded bank has it. Shows
// whether a ported move's motions are found in a match.
namespace {
const std::vector<uint32_t>& MoveLogIds() {
  static const std::vector<uint32_t> ids = [] {
    std::vector<uint32_t> v;
    if (const char* e = std::getenv("SVR2011_TEST_MOVE_LOG"))
      for (const char* q = e; *q;) {
        if (const long n = std::strtol(q, nullptr, 10); n > 0) v.push_back(uint32_t(n));
        while (*q && *q != ',') ++q;
        if (*q == ',') ++q;
      }
    return v;
  }();
  return ids;
}
}  // namespace
// Test aid: SVR2011_TEST_MOTION_SWAP=<id>=<new id>[,...] - a lookup of a motion
// with that id (any x, body tracks y 0/1) gets the new id's (x 0) instead: the
// select screen's model, or a stance, plays a chosen motion (an in-game
// motion viewer with a fixed camera).
const std::vector<std::pair<uint32_t, uint32_t>>& MotionSwaps() {
  static const std::vector<std::pair<uint32_t, uint32_t>> v = [] {
    std::vector<std::pair<uint32_t, uint32_t>> out;
    if (const char* e = std::getenv("SVR2011_TEST_MOTION_SWAP"))
      for (const char* q = e; *q;) {
        char* end = nullptr;
        const unsigned long a = std::strtoul(q, &end, 10);
        if (end == q || *end != '=') break;
        const unsigned long b = std::strtoul(end + 1, &end, 10);
        out.push_back({uint32_t(a), uint32_t(b)});
        for (q = end; *q == ',' || *q == ' ';) ++q;
      }
    return out;
  }();
  return v;
}
// A bank whose keys are no longer all in order: a move pack's new YMBs motions
// go after the stock entries (move_packs.cpp: the game keeps YMBs motions by
// their place), and the game's binary search (sub_823941F8) then missed stock
// keys whose search path ran into that tail - with Sabu or The Sandman
// installed, Surfboard Stretch (21201) wasn't found: ground submissions froze
// in matches and in the Move-Set preview (camera left on the apron). A miss in
// such a bank is looked up again: binary search over the sorted part, then the
// tail one by one. Returns the bank's +272 (as the game's) and *index; 0 if
// none has the key.
// (Not covered: sub_82394740, a second bank search at motion start - no tail
// fallback; it only reads a per-slot byte, 0 for m.pac, so harmless so far.)
namespace {
uint8_t* GuestAt(uint8_t* base, uint32_t a) { return base + a + REX_PHYS_HOST_OFFSET(a); }  // (as the game's loads)
struct BankOrder { uint32_t count = 0, last = 0, sorted = 0; };  // sorted: entries in order from 0
std::mutex g_order_mutex;
std::unordered_map<uint32_t, BankOrder> g_order;  // bank -> its order (checked again when count or last key change)
uint32_t SortedPrefix(uint8_t* base, uint32_t bank, uint32_t count) {
  const uint8_t* e = GuestAt(base, bank + 276);
  const uint32_t last = Rd32(e + (count - 1) * 16);
  std::lock_guard lock(g_order_mutex);
  BankOrder& o = g_order[bank];
  if (o.count == count && o.last == last && o.sorted) return o.sorted;
  uint32_t n = 1;
  while (n < count && Rd32(e + n * 16) > Rd32(e + (n - 1) * 16)) ++n;
  o = {count, last, n};
  return n;
}
// A bank in a list that can't be one (2.1.6 report 20261030-212436-89cfee: every match crashed at its start - a
// slot's "bank" said 0xB7C4EFFF entries and the game's search read its last one 2 GB away, guest 0x21BAD310; a heavy
// install, 53 packs, updated in place from 2.1.3): its count over 65535. -> the bank's +0 adjusted (as the game does)
// or 0 when the slot is empty or fine; *bad true when it isn't a bank.
uint32_t BankAt(uint8_t* base, uint32_t banks, uint32_t k, bool* bad) {
  constexpr uint32_t kYmks = 0x734B4D59, kYmbs = 0x73424D59;  // (as the game reads them)
  *bad = false;
  uint32_t b = Rd32(GuestAt(base, banks + 4 * k));
  if (!b) return 0;
  const uint32_t magic = Rd32(GuestAt(base, b));
  if (magic != kYmks && magic != kYmbs) b -= 16;
  const uint32_t count = Rd32(GuestAt(base, b + 272));
  if (!count) return 0;
  // (only the count: packs leave banks out of order - their YMBs motions after the stock ones - and a key's id can
  // carry the 0x8000 flag, so key checks threw out good banks and their motions went missing)
  if (count > 65535) *bad = true;
  return b;
}

// Test aids: SVR2011_TEST_BAD_BANK=1 - each search goes over a copy of its list with a fake bank whose last entry
// is the report's fault address in its first empty slot - the game's own list untouched;
// SVR2011_TEST_BANK_GUARD_OFF=1 - the game's searches only (the crash).
bool BankGuardOff() {
  static const bool off = std::getenv("SVR2011_TEST_BANK_GUARD_OFF") != nullptr;
  return off;
}
uint32_t TestListWithBadBank(uint8_t* base, uint32_t banks) {  // -> the copy to search instead, or banks
  static const bool on = std::getenv("SVR2011_TEST_BAD_BANK") != nullptr;
  if (!on || !banks || !g_memory) return banks;
  static uint32_t fake = 0;
  thread_local uint32_t copy = 0;  // (each thread its own: searches run on several at once)
  {
    static std::mutex mu;
    std::lock_guard lock(mu);
    if (!fake && (fake = g_memory->SystemHeapAlloc(512)) != 0) {
      uint8_t* f = GuestAt(base, fake);
      std::memset(f, 0, 512);
      // (its count puts its last entry on the report's fault, guest 0x21BAD310 - unmapped, as there)
      const uint32_t n = (0x21BAD314u - (fake + 276)) / 16 + 1;
      const uint8_t magic[4] = {0x73, 0x4B, 0x4D, 0x59}, count[4] = {uint8_t(n >> 24), uint8_t(n >> 16), uint8_t(n >> 8), uint8_t(n)};
      std::memcpy(f, magic, 4), std::memcpy(f + 272, count, 4);  // (magic read as 0x734B4D59)
      REXLOG_INFO("[svr2011] motion banks: test - a fake bank at {:08X} (count {:08X})", fake, n);
    }
  }
  if (!copy) copy = g_memory->SystemHeapAlloc(512);
  if (!fake || !copy) return banks;
  uint8_t* c = GuestAt(base, copy);
  std::memcpy(c, GuestAt(base, banks), 272 + 68);  // (the 68 slots, then their bytes)
  for (uint32_t k = 0; k < 68; ++k)
    if (!Rd32(c + 4 * k)) {
      c[4 * k] = uint8_t(fake >> 24), c[4 * k + 1] = uint8_t(fake >> 16), c[4 * k + 2] = uint8_t(fake >> 8), c[4 * k + 3] = uint8_t(fake);
      return copy;
    }
  return banks;
}

// Any such bank in the list - the game's own search isn't safe with it. -> its slot (and what it held), or -1.
int BadBankSlot(uint8_t* base, uint32_t banks, uint32_t* bank = nullptr, uint32_t* count = nullptr) {
  for (uint32_t k = 0; k < 68; ++k) {
    bool bad;
    const uint32_t b = BankAt(base, banks, k, &bad);
    if (bad) {
      if (bank) *bank = b;
      if (count) *count = Rd32(GuestAt(base, b + 272));
      return int(k);
    }
  }
  return -1;
}

uint32_t FindInUnsortedBanks(uint8_t* base, uint32_t banks, uint32_t key, uint32_t out, bool all = false,
                             uint32_t* slot = nullptr) {
  for (uint32_t k = 0; k < 68; ++k) {
    bool bad;
    const uint32_t b = BankAt(base, banks, k, &bad);
    if (!b || bad) continue;
    const uint32_t count = Rd32(GuestAt(base, b + 272));
    if (!all && count > 20000) continue;
    const uint32_t sorted = SortedPrefix(base, b, count);
    if (sorted >= count && !all) continue;  // (in order: the game's search was right)
    const uint8_t* e = GuestAt(base, b + 276);
    int lo = 0, hi = int(sorted) - 1, at = -1;
    while (lo <= hi) {
      const int mid = (lo + hi) / 2;
      const uint32_t v = Rd32(e + mid * 16);
      if (v == key) { at = mid; break; }
      if (v < key) lo = mid + 1; else hi = mid - 1;
    }
    for (uint32_t i = sorted; at < 0 && i < count; ++i)
      if (Rd32(e + i * 16) == key) at = int(i);
    if (at < 0) continue;
    if (out) {
      uint8_t* q = GuestAt(base, out);
      q[0] = uint8_t(uint32_t(at) >> 24), q[1] = uint8_t(uint32_t(at) >> 16), q[2] = uint8_t(uint32_t(at) >> 8), q[3] = uint8_t(at);
    }
    if (slot) *slot = k;
    return b + 272;
  }
  return 0;
}
}  // namespace

// HCTP rooms: a weapon's motions from the HCTP set (re_weapons.md 4.1). The room's bank carries them under a private x,
// 0xC0 | <the weapon's type>, completed with the game's own of that type. In an HCTP room an id 14000-15999 asked with
// a type (x 2-63) is answered from that x when the list asked has the id there on any track - for all its tracks then,
// so man, victim and weapon play the same set. Both bank searches use this. Writes nothing; elsewhere x stays as it is.
//
// A ring match with a backstage room loaded (backstage_access.h): a room's weapon keeps its own motions at the ring too. There the ring's own
// weapons are about as well, the steel chair of the same type 3 as HCTP's, so the type can't decide: the weapon does, by what it is in this
// match (RoomsOwnWeapon), never by its bare number. A search doesn't say who asks, but every one made for a motion that plays has the id and
// type out of the +212 / +216 of the man or weapon it plays on. So: whoever has just that motion now, and for a man the weapon it was set
// with - his own (y 0), or his partner's (y 1, the two with each other at +96), noted as it is set. The private x stays inside the searches:
// about 30 functions of the game's test a weapon's type (3, 33, below 90 ..), and those keep reading it.
//
// A weapon MOD with motions of its own (weapon_motions.h: Mods/Weapons/<folder>/motions.txt, the 2K24 microphone) goes the same
// way, in every match, with or without a room: its set lies in the banks under a number of the mod's own (128-191; the rooms'
// 0xC0 | type is 192-255, so the two never meet), and two mods made like the same weapon have two numbers. So "is it a room's
// weapon" is a number here, not a yes: 0 none, else the x its motions are searched under (OwnXOf). Without a weapon mod that
// has a set nothing changes for the rooms: every answer is 0 or 0xC0 | type as before.
namespace {
constexpr uint32_t kWeaponObjects = 0x82DE0220, kMenAt = 0x82E3CC50;
struct SetNow {
  uint32_t object = 0, id = 0, x = 0;
  uint32_t own = 0;  // (the x its own set is under; 0: the game's)
};
thread_local SetNow t_set;           // (the motion being set on this thread: the game searches for it at once)
thread_local uint32_t t_player = 0;  // (the man or weapon whose motion is being played on)
struct ManPlays {
  std::atomic<uint32_t> object{0}, key{0};  // (key: id << 16 | x << 8 | the own x of the weapon in it, 0 where it is the game's)
};
ManPlays g_man_plays[6];

uint32_t HeldBy(const uint8_t* base, uint32_t man) {
  const uint32_t k = Rd32(base + man + 1828);
  return k < 72 ? Rd32(base + kWeaponObjects + 4 * k) : 0;
}
int ManSlot(const uint8_t* base, uint32_t who) {
  for (int i = 0; i < 6; ++i)
    if (who && Rd32(base + kMenAt + 4 * uint32_t(i)) == who) return i;
  return -1;
}
bool InBanks(uint8_t* base, uint32_t banks, uint32_t id, uint32_t x) {
  for (uint32_t y = 0; y < 3; ++y)
    if (FindInUnsortedBanks(base, banks, id << 16 | x << 8 | y, 0, true)) return true;
  return false;
}
// The x weapon `w` plays motion `id` of type `x` under, or 0 (the game's): a room's weapon while a room is loaded with the
// match (0xC0 | type, whatever the id - the search falls back an id at a time), else a weapon mod with a set that has the
// id (its private x; never online - WeaponMotionX).
uint32_t OwnXOf(const uint8_t* base, uint32_t w, uint32_t id, uint32_t x, bool rooms) {
  if (!w) return 0;
  const uint32_t model = Rd32(base + w + 80);
  if (rooms && svr2011::RoomsOwnWeapon(model)) return 0xC0 | x;
  const int own = svr2011::WeaponMotionX(int(model), int(x), id);
  return own >= 0 ? uint32_t(own) : 0;
}
uint32_t RingWeaponOwn(uint8_t* base, uint32_t banks, uint32_t id, uint32_t x) {
  if (t_set.object && t_set.id == id && t_set.x == x) return t_set.own;
  const bool rooms = svr2011::BackstageAccessRow(base) >= 0;
  int own = 0, others = 0;
  int64_t player = -1;
  uint32_t own_x = 0;
  bool two = false;  // (two weapons with different sets of their own in the same motion)
  const auto count = [&](uint32_t object, uint32_t ox) {
    ++(ox ? own : others);
    if (ox) two = two || (own_x && own_x != ox), own_x = own_x ? own_x : ox;
    if (object == t_player) player = ox;
  };
  const auto plays = [&](uint32_t o) { return o && (Rd32(base + o + 212) & 0x7FFF) == id && Rd32(base + o + 216) == x; };
  uint32_t held = 0;
  bool held_two = false, held_other = false;
  for (uint32_t i = 0; i < 6; ++i) {
    const uint32_t f = Rd32(base + kMenAt + 4 * i);
    if (!f) continue;
    if (plays(f)) {
      const uint32_t key = g_man_plays[i].key;
      // (set without a type - the hold after a pick-up is asked with x 0 and gets the held weapon's inside the game: his
      // weapon says it. Before, he counted as one of the ring's then, and held a weapon mod by the like's pose: Testing, 30 Dec)
      const bool known = g_man_plays[i].object == f && (key >> 8) == (id << 8 | x);
      const uint32_t w = known ? 0 : HeldBy(base, f);
      count(f, known ? key & 0xFF : w && Rd32(base + w + 1156) == x ? OwnXOf(base, w, id, x, rooms) : 0);
    }
    if (const uint32_t w = HeldBy(base, f); w && Rd32(base + w + 1156) == x) {
      if (const uint32_t ox = OwnXOf(base, w, id, x, rooms)) held_two = held_two || (held && held != ox), held = held ? held : ox;
      else held_other = true;
    }
  }
  for (uint32_t i = 0; i < 72; ++i)
    if (const uint32_t w = Rd32(base + kWeaponObjects + 4 * i); plays(w)) count(w, OwnXOf(base, w, id, x, rooms));
  if ((own && others) || two) {  // (a weapon with its own set and one without - or with another set - in the same motion)
    if (player >= 0) return uint32_t(player);
    static std::atomic<int> told{0};
    if (told.fetch_add(1) < 5) REXLOG_INFO("backstage access: motion {} of type {} asked while a room's weapon and one of the ring's play it: the ring's", id, x);
    return 0;
  }
  if (own || others) return own ? own_x : 0;
  // (nobody plays it: "is there such a motion?" before it is set. The ring match has none at all for some of the rooms' types)
  return held && !held_two && !held_other && !InBanks(base, banks, id, x) ? held : 0;
}
uint32_t RingWeaponX(uint8_t* base, uint32_t banks, uint32_t id, uint32_t x) {
  if (svr2011::BackstageAccessRow(base) < 0 && !svr2011::WeaponMotionType(x)) return x;  // (no room, and no weapon mod of this type has a set)
  const uint32_t own = RingWeaponOwn(base, banks, id, x);
  if (!own || !InBanks(base, banks, id, own)) return x;
  if (own >= 0xC0) {
    static std::atomic<uint64_t> told{0};
    if (!(told.fetch_or(1ull << x) >> x & 1)) REXLOG_INFO("backstage access: type {} plays the rooms' own motions at the ring (first {})", x, id);
  } else {
    static std::atomic<uint64_t> told{0};  // (once a private x: 128-191)
    if (!(told.fetch_or(1ull << (own & 63)) >> (own & 63) & 1))
      REXLOG_INFO("[svr2011] weapon motions: a weapon mod of type {} plays its own motions under x {} (first {})", x, own, id);
  }
  return own;
}
struct PlayerNow {
  explicit PlayerNow(uint32_t object) : was(t_player) { t_player = object; }
  ~PlayerNow() { t_player = was; }
  uint32_t was;
};
}  // namespace

// Every motion set on a man or a weapon (object, id, x, y).
REX_EXTERN(__imp__sub_82395E10);
REX_HOOK_RAW(sub_82395E10) {
  const uint32_t object = ctx.r3.u32, id = ctx.r4.u32 & 0x7FFF, x = ctx.r5.u32, y = ctx.r6.u32;
  if (object) svr2011::NoteMotionSet(object, id);
  if (object && id >= 32100 && id < 32120) svr2011::NoteSceneBeforeBell(ctx, base, object, id);  // (ring_rules.h)
  const bool rooms = svr2011::BackstageAccessRow(base) >= 0;
  if (!object || id < 14000 || id >= 16000 || x < 2 || x > 63 || (!rooms && !svr2011::WeaponMotionType(x))) return __imp__sub_82395E10(ctx, base);
  uint32_t weapon = 0;
  const int man = ManSlot(base, object);
  if (man >= 0) {
    if (y == 0) weapon = HeldBy(base, object);
    else if (const uint32_t other = Rd32(base + object + 96); y == 1 && ManSlot(base, other) >= 0 && Rd32(base + other + 96) == object) weapon = HeldBy(base, other);
  } else {
    for (uint32_t i = 0; i < 72 && !weapon; ++i)
      if (Rd32(base + kWeaponObjects + 4 * i) == object) weapon = object;
  }
  const uint32_t own = weapon && (weapon == object || Rd32(base + weapon + 1156) == x) ? OwnXOf(base, weapon, id, x, rooms) : 0;
  if (man >= 0) g_man_plays[man].object = object, g_man_plays[man].key = id << 16 | x << 8 | own;
  const SetNow was = t_set;
  t_set = {object, id, x, own};
  __imp__sub_82395E10(ctx, base);
  t_set = was;
}
// A match starts on a temporary copy of the motions; the bell doesn't wait for its own. They are loaded beside it, and once they are all in (sub_82181DD0,
// its state +16 = 2) the game changes over to them and frees the copy. A player keeps the address of the motion it plays (part +36, for the key +32) and
// searches again only for another key. The game sees to the men itself; an OBJECT with a motion of the copy went on from the freed memory, and with the next file
// loaded over that it read rubbish: all five crashes of 30 Dec (lr 823C1CD4) were an object of a room mod with the number 13110, one of the game's own (its entry in
// the copy at A93C4AC0). The original has no such object. Now a player whose address lies in the freed copy searches again: for room mods with such numbers.
// The copy is /MOTP/GAME (poses reduced, marks laid out another way), the match's own are /MOT/BM00.. cut down to the match (sub_82162FF0, sub_82162960). Of 16,754
// motions in both, 20 have another length and most other pose data; 277 are in the copy only (all 20900-20999). So after the change the player must read the own one.
// Online there is no copy: a match loads its own set straight (sub_82164050; Online measured it, 30 Dec). A Rumble online isn't looked at.
// Test aids: SVR2011_TEST_MOTIONS_LATE=<match clock> changes over no earlier than that; SVR2011_TEST_MOTIONS_SPOIL=1 fills the copy with 5A as it goes;
// SVR2011_TEST_MOTIONS_KEEP=1 leaves the cure out (with both of the others: the crash at will).
namespace {
constexpr uint32_t kMotionSets = 0x82DE0350, kMotionSetSize = 352, kBellClock = 0x82E3CD0C;
std::atomic<uint32_t> g_old_motions{0}, g_old_motions_end{0};  // (the freed copy)
std::atomic<uint32_t> g_start_motions{0}, g_start_motions_size{0};  // (the copy a match starts on, while it's there)
std::atomic<int> g_old_players{0}, g_old_slots{0};
int MotionsTest(const char* name) {
  const char* v = std::getenv(name);
  return v ? std::atoi(v) : 0;
}
bool InOldMotions(uint32_t at) {
  const uint32_t old = g_old_motions;
  return old && at >= old && at < g_old_motions_end;
}
// What was found in the updates after the change, counted from the players themselves (after their own step): one line, 120 updates later.
constexpr const char* kPlayerKind[] = {"player", "slot player", "face player"};
struct MotionCount {
  std::mutex mutex;
  std::set<uint32_t> seen[3], old[3], left[3];
  uint32_t until = 0;
} g_motion_count;
std::atomic<bool> g_motion_counting{false};
void CountPlayer(uint32_t clock, int kind, uint32_t who, bool was_old, bool is_old) {
  if (!g_motion_counting) return;
  auto& c = g_motion_count;
  std::lock_guard lock(c.mutex);
  if (!g_motion_counting) return;
  c.seen[kind].insert(who);
  if (was_old) c.old[kind].insert(who);
  if (is_old) c.left[kind].insert(who);
  else c.left[kind].erase(who);
  if (int32_t(clock - c.until) < 0) return;
  g_motion_counting = false;
  REXLOG_INFO("[svr2011] motions: 120 updates after the change - players looked at: {} bodies, {} slots, {} faces; found in the freed copy: {}, {}, {}; still in it: {}, {}, {}",
              c.seen[0].size(), c.seen[1].size(), c.seen[2].size(), c.old[0].size(), c.old[1].size(), c.old[2].size(), c.left[0].size(), c.left[1].size(),
              c.left[2].size());
}
// (a found player: said after its own step, from where it stands then)
void SayPlayer(int kind, std::string who, uint32_t at, bool is_old) {
  if ((kind ? g_old_slots : g_old_players)++ >= 12) return;
  REXLOG_INFO("[svr2011] motions: a {} was still in the freed copy ({}, {:08X}): {}", kPlayerKind[kind], who, at,
              !is_old ? "looked up again" : MotionsTest("SVR2011_TEST_MOTIONS_KEEP") ? "TEST: left there" : "not among the match's own, left there");
}
}  // namespace
REX_EXTERN(__imp__sub_82181DD0);
REX_HOOK_RAW(sub_82181DD0) {
  const uint32_t sets = Rd32(base + kMotionSets), now = sets ? Rd32(base + sets + 704) : 2;
  if (Rd32(base + ctx.r3.u32 + 16) != 2 || now > 1 || !Rd32(base + sets + kMotionSetSize * (now ^ 1) + 324)) return __imp__sub_82181DD0(ctx, base);
  static const int late = MotionsTest("SVR2011_TEST_MOTIONS_LATE"), spoil = MotionsTest("SVR2011_TEST_MOTIONS_SPOIL");
  const uint32_t clock = Rd32(base + kBellClock);
  if (int32_t(clock) < late) {
    ctx.r3.u64 = 0;  // (as while they are still being loaded)
    return;
  }
  const uint32_t set = sets + kMotionSetSize * now, copy = Rd32(base + set + 328);
  // (the set's own size, +336, is filled only for the match's own buffer: 0 here)
  const uint32_t size = copy && copy == g_start_motions ? g_start_motions_size.load() : 0;
  if (spoil && size) std::memset(base + copy, 0x5A, size);  // (not FF: a length of -1 reads as a motion that is over)
  __imp__sub_82181DD0(ctx, base);
  if (!copy || Rd32(base + set + 328)) return;
  g_old_players = 0;
  g_old_motions_end = copy + size, g_old_motions = copy;
  {
    std::lock_guard lock(g_motion_count.mutex);
    for (int k = 0; k < 3; ++k) g_motion_count.seen[k].clear(), g_motion_count.old[k].clear(), g_motion_count.left[k].clear();
    g_motion_count.until = clock + 120, g_motion_counting = true;
  }
  REXLOG_INFO("[svr2011] motions: the match's own are in at match clock {}, the copy it started on is freed ({:08X}, {} KB){}", clock, copy, size >> 10,
              spoil && size ? " - TEST: filled with 5A" : "");
  if (!size) REXLOG_WARN("[svr2011] motions: the size of the copy isn't known, players that are still in it won't be found");
}
// (the next match's copy is made: it may lie at the same address)
REX_EXTERN(__imp__sub_82164050);
REX_HOOK_RAW(sub_82164050) {
  g_old_motions = 0;
  __imp__sub_82164050(ctx, base);
}
// The copy a match starts on is in (/MOTP/GAME, a Rumble's /MOT/RRBS; r4 its buffer): the game frees both sets' older ones here and notes the new one. Its size is
// read from the file's own table (PACH, the count, then number, place and size of each part; r5 is the size only where the file came from the cache). sub_82164050 above runs only for the Rumbles and without a start's copy, so the last match's range is forgotten here.
REX_EXTERN(__imp__sub_82161400);
REX_HOOK_RAW(sub_82161400) {
  const uint32_t copy = ctx.r4.u32;
  g_old_motions = 0, g_old_slots = 0, g_motion_counting = false;
  uint64_t size = 0;
  if (copy && !std::memcmp(base + copy, "PACH", 4)) {
    const auto le = [&](uint32_t at) { return __builtin_bswap32(Rd32(base + at)); };
    const uint32_t parts = le(copy + 4);
    for (uint32_t i = 0; i < parts && parts <= 4096; ++i) size = std::max(size, uint64_t(8) + 12 * parts + le(copy + 12 + 12 * i) + le(copy + 16 + 12 * i));
  }
  g_start_motions = copy, g_start_motions_size = size >= 0x10000 && size <= 0x4000000 ? uint32_t(size) : 0;
  __imp__sub_82161400(ctx, base);
}
// A man's or weapon's motion played on (its part r3: +52 whose), and its sound marks (r3 who): they search by the key again.
REX_EXTERN(sub_823941F8);
REX_EXTERN(__imp__sub_823C1B10);
REX_HOOK_RAW(sub_823C1B10) {
  const PlayerNow now((svr2011::BackstageAccessRow(base) >= 0 || svr2011::WeaponMotionAny()) && ctx.r3.u32 ? Rd32(base + ctx.r3.u32 + 52) : 0);
  // (no motion wanted, whose +212 = -1: the game reads nothing of it)
  const uint32_t part = ctx.r3.u32, whose = Rd32(base + part + 52);
  const auto in_old = [&] { return InOldMotions(Rd32(base + part + 36)) || InOldMotions(Rd32(base + part + 96)); };  // (+96: the same address, kept a second time)
  const bool plays = g_old_motions && whose && Rd32(base + whose + 212) != 0xFFFFFFFF, was = plays && in_old();
  if (!was) {
    __imp__sub_823C1B10(ctx, base);
    if (plays) CountPlayer(Rd32(base + kBellClock), 0, part, false, in_old());
    return;
  }
  static const bool keep = MotionsTest("SVR2011_TEST_MOTIONS_KEEP") != 0;
  const uint32_t key = Rd32(base + part + 32), at = Rd32(base + part + 36);
  // (is it among the match's own? they are cut down to what the match needs: without it the player would stand still for good, so it stays as it was)
  const auto saved = ctx;
  ctx.r1.u64 = (saved.r1.u32 - 0x100) & ~15u;
  ctx.r3.u64 = Rd32(base + part + 76), ctx.r4.u64 = key >> 16, ctx.r5.u64 = key >> 8 & 0xFF, ctx.r6.u64 = key & 0xFF, ctx.r7.u64 = ctx.r1.u32 + 0x80;
  sub_823941F8(ctx, base);
  const uint32_t found = ctx.r3.u32;
  ctx = saved;
  if (found && !InOldMotions(found) && !keep) Wr32(base + part + 32, 0xFFFFFFFF), Wr32(base + part + 36, 0), Wr32(base + part + 96, 0);
  __imp__sub_823C1B10(ctx, base);
  SayPlayer(0, fmt::format("person {}, object {:08X}, motion {}", ManSlot(base, whose), whose, key >> 16), at, in_old());
  CountPlayer(Rd32(base + kBellClock), 0, part, true, in_old());
}
// Two more keep an entry of a bank and search again only where the number in that entry has changed, so they too went on from the freed copy: the 16 slots of an
// object (r3, 40 bytes each: +0 / +4 / +8 the motion, +16 the entry, +24 looked up; r4 the banks) - on 30 Dec a room object with the number of a motion of the
// game's had its fade of the whole screen from there, long after the change - and the faces (r3 the banks, r4 where the entry is kept, r5 / r6 / r7 the motion).
// The game's other two, the blended and the paired motions, it clears itself at the change.
REX_EXTERN(sub_82394308);
namespace {
uint32_t FindMotion(PPCContext& ctx, uint8_t* base, uint32_t banks, uint32_t id, uint32_t x, uint32_t y) {
  const auto saved = ctx;
  ctx.r1.u64 = (saved.r1.u32 - 0x100) & ~15u;
  ctx.r3.u64 = banks, ctx.r4.u64 = id, ctx.r5.u64 = x, ctx.r6.u64 = y;
  sub_82394308(ctx, base);
  const uint32_t found = ctx.r3.u32;
  ctx = saved;
  return found;
}
}  // namespace
REX_EXTERN(__imp__sub_823C76D8);
REX_HOOK_RAW(sub_823C76D8) {
  const uint32_t slot = ctx.r3.u32, at = slot ? Rd32(base + slot + 16) : 0;
  const uint32_t id = slot ? Rd32(base + slot) : 0, x = slot ? Rd32(base + slot + 4) : 0, y = slot ? Rd32(base + slot + 8) : 0;
  const bool was = InOldMotions(at);
  static const bool keep = MotionsTest("SVR2011_TEST_MOTIONS_KEEP") != 0;
  if (was && !keep) {
    const uint32_t found = FindMotion(ctx, base, ctx.r4.u32, id, x, y);
    if (found && !InOldMotions(found)) Wr32(base + slot + 16, 0), Wr32(base + slot + 24, 0);
  }
  __imp__sub_823C76D8(ctx, base);
  if (!slot || !g_old_motions) return;
  const bool is = InOldMotions(Rd32(base + slot + 16));
  if (was) SayPlayer(1, fmt::format("slot {:08X}, motion {} {} {}", slot, id, x, y), at, is);
  CountPlayer(Rd32(base + kBellClock), 1, slot, was, is);
}
REX_EXTERN(__imp__sub_823B08E8);
REX_HOOK_RAW(sub_823B08E8) {
  const uint32_t banks = ctx.r3.u32, kept = ctx.r4.u32, at = banks ? Rd32(base + kept) : 0, id = ctx.r5.u32, x = ctx.r6.u32, y = ctx.r7.u32;
  const bool was = InOldMotions(at);
  static const bool keep = MotionsTest("SVR2011_TEST_MOTIONS_KEEP") != 0;
  if (was && !keep) {
    const uint32_t found = FindMotion(ctx, base, banks, id, x, y);
    if (found && !InOldMotions(found)) Wr32(base + kept, 0);
  }
  __imp__sub_823B08E8(ctx, base);
  if (!banks || !g_old_motions) return;
  const bool is = InOldMotions(Rd32(base + kept));
  if (was) SayPlayer(2, fmt::format("kept at {:08X}, motion {} {} {}", kept, id, x, y), at, is);
  CountPlayer(Rd32(base + kBellClock), 2, kept, was, is);
}
REX_EXTERN(__imp__sub_82309798);
REX_HOOK_RAW(sub_82309798) {
  const PlayerNow now(svr2011::BackstageAccessRow(base) >= 0 || svr2011::WeaponMotionAny() ? ctx.r3.u32 : 0);
  __imp__sub_82309798(ctx, base);
}

namespace {
uint32_t HctpWeaponX(uint8_t* base, uint32_t banks, uint32_t id, uint32_t x) {
  if (!banks || id < 14000 || id >= 16000 || x < 2 || x > 63) return x;
  if (!svr2011::HctpInRoomMatch()) return RingWeaponX(base, banks, id, x);
  const uint32_t own = 0xC0 | x;
  for (uint32_t y = 0; y < 3; ++y)
    if (FindInUnsortedBanks(base, banks, id << 16 | own << 8 | y, 0, true)) return own;
  // (once a type: no HCTP motion of it for the first id asked - a type without a set, an id neither game's set has, or
  // another list than the room's)
  static std::atomic<uint64_t> told{0};
  if (!(told.fetch_or(1ull << x) >> x & 1))
    REXLOG_INFO("[svr2011] weapons: HCTP room - list {:08X} has no motion {} under x {} (type {}): the game's own", banks,
                id, own, x);
  // (and once an id and type, where the game's own search has nothing either, under this type or under none: this line should never come)
  static std::mutex mutex;
  static std::set<uint32_t> looked;
  std::lock_guard lock(mutex);
  if (looked.size() < 1000 && looked.insert(id << 8 | x).second) {
    bool any = false;
    for (uint32_t y = 0; y < 3 && !any; ++y)
      any = FindInUnsortedBanks(base, banks, id << 16 | x << 8 | y, 0, true) || FindInUnsortedBanks(base, banks, id << 16 | y, 0, true);
    if (!any) REXLOG_WARN("[svr2011] weapons: HCTP room - motion {} of type {} found in no set, the game's own neither (list {:08X})", id, x, banks);
  }
  return x;
}
}  // namespace

// Has a room's match the motion 'id' for weapons of this type? 2: HCTP's own (a set is in), 1: only the game's, 0: neither. A question, no log.
// (Also in a ring match with a room loaded: there by the type alone, so ask it for a room's weapon only - the ring's own chair has HCTP's chair's type.)
int svr2011::HctpWeaponMotion(uint8_t* base, uint32_t id, uint32_t type) {
  const uint32_t banks = Rd32(base + 0x82E3CC40);
  if (!banks || (!svr2011::HctpInRoomMatch() && svr2011::BackstageAccessRow(base) < 0)) return 0;
  for (uint32_t y = 0; y < 3; ++y)
    if (FindInUnsortedBanks(base, banks, id << 16 | (0xC0 | type) << 8 | y, 0, true)) return 2;
  for (uint32_t y = 0; y < 3; ++y)
    if (FindInUnsortedBanks(base, banks, id << 16 | type << 8 | y, 0, true) || FindInUnsortedBanks(base, banks, id << 16 | y, 0, true)) return 1;
  return 0;
}

// Test aid: SVR2011_TEST_BANK_COPY=1 - each bank the match load copies and trims into heap 42 (sub_82163808: the bank,
// dest, trimmed size back): where each lands and its size, for what overwrites one (report d10f64).
REX_EXTERN(__imp__sub_82163808);
REX_HOOK_RAW(sub_82163808) {
  static const bool log = std::getenv("SVR2011_TEST_BANK_COPY") != nullptr;
  const uint32_t src = ctx.r4.u32, dest = ctx.r5.u32, entry = ctx.r6.u32;
  const uint32_t table = Rd32(GuestAt(base, ctx.r3.u32 + 48));
  __imp__sub_82163808(ctx, base);
  // (what this match keeps past the 36 MB buffer's end would land on heap 42's other blocks: said once)
  if (table) {
    const uint32_t set = table + 352 * (Rd32(GuestAt(base, table + 704)) ^ 1), buffer = Rd32(GuestAt(base, set + 344));
    const uint32_t size = Rd32(GuestAt(base, set + 336));
    static bool told = false;
    if (!told && dest + ctx.r3.u32 > buffer + size) {
      told = true;
      REXLOG_ERROR("[svr2011] motion banks: this match keeps more than the {} MB motion buffer holds (bank at {:08X}, {} bytes)",
                   size >> 20, dest, ctx.r3.u32);
    }
  }
  if (log)
    REXLOG_INFO("[svr2011] bank copy: {:08X} ({} bytes) -> {:08X}, {} bytes back, count {}", src, entry, dest, ctx.r3.u32,
                Rd32(GuestAt(base, dest + 272)));
}

// The second bank search, at a motion's start: sub_82394740(banks, id, x, y) -> the per-slot byte at banks + 272 + k
// of the bank k that has the key (0 if none) - it reads each bank as sub_823941F8 does, so a slot that isn't a bank
// (BankAt) crashed it the same way: then the search here over the good banks.
REX_EXTERN(__imp__sub_82394740);
REX_HOOK_RAW(sub_82394740) {
  const uint32_t banks = TestListWithBadBank(base, ctx.r3.u32);
  ctx.r3.u64 = banks;
  const uint32_t asked = ctx.r5.u32 & 0xFF, x = HctpWeaponX(base, banks, ctx.r4.u32 & 0xFFFF, asked);
  // (an HCTP weapon motion: the search here, which also sees the keys behind a bank's sorted part)
  if (x == asked && (!banks || BankGuardOff() || BadBankSlot(base, banks) < 0)) {
    __imp__sub_82394740(ctx, base);
    return;
  }
  const uint32_t key = (ctx.r4.u32 & 0xFFFF) << 16 | x << 8 | (ctx.r6.u32 & 0xFF);
  uint32_t slot = 0;
  ctx.r3.u64 = FindInUnsortedBanks(base, banks, key, 0, true, &slot) ? *GuestAt(base, banks + 272 + slot) : 0u;
}

// The bank lists the motion searches use (model_mem.cpp's fallback reclaim: a block a list's bank still points into is
// not freed). The last 64 lists seen; a list freed since may still be named - the reclaim then keeps a block it
// could have freed, never the other way.
namespace {
std::mutex g_bank_lists_mutex;
uint32_t g_bank_lists[64] = {};
uint32_t g_bank_lists_next = 0;
std::atomic<uint32_t> g_bank_list_last{0};
void NoteBankList(uint32_t banks) {
  if (!banks || g_bank_list_last.exchange(banks, std::memory_order_relaxed) == banks) return;
  std::lock_guard lock(g_bank_lists_mutex);
  for (uint32_t l : g_bank_lists)
    if (l == banks) return;
  g_bank_lists[g_bank_lists_next++ % 64] = banks;
}
}  // namespace

namespace svr2011 {
// "list L slot K (bank B)" for the first bank of a noted list inside [lo, lo + size), or empty; *lists: how many
// lists were looked at.
std::string BankListPointingInto(uint8_t* base, uint32_t lo, uint32_t size, uint32_t* lists) {
  std::lock_guard lock(g_bank_lists_mutex);
  uint32_t n = 0;
  std::string hit;
  for (uint32_t l : g_bank_lists) {
    if (!l) continue;
    ++n;
    for (uint32_t k = 0; k < 68 && hit.empty(); ++k) {
      const uint32_t b = Rd32(GuestAt(base, l + 4 * k));
      if (b >= lo && b - lo < size) hit = fmt::format("list {:08X} slot {} (bank {:08X})", l, k, b);
    }
  }
  if (lists) *lists = n;
  return hit;
}
}  // namespace svr2011

namespace svr2011::hctp {
uint32_t ArmedWalkFind(uint8_t* base, uint32_t id, uint32_t x, uint32_t y, uint32_t* index);  // (hctp/armwalk.cpp)
}

REX_EXTERN(__imp__sub_823941F8);
REX_HOOK_RAW(sub_823941F8) {
  NoteBankList(ctx.r3.u32);
  const auto& ids = MoveLogIds();
  uint32_t id = ctx.r4.u32 & 0xFFFF, x = ctx.r5.u32 & 0xFF;
  const uint32_t y = ctx.r6.u32 & 0xFF;
  // (HCTP's walk with a weapon in the HCTP rooms: a bank of its own, under numbers no bank of the game's has - hctp/armwalk.cpp)
  // (and the men's stances, 26000 + the stance: only when it asks for them itself)
  if ((id >= 20410 && id <= 20426) || (id >= 27700 && id <= 27859)) {
    uint32_t index = 0;
    const uint32_t found = svr2011::hctp::ArmedWalkFind(base, id, x, y, &index);
    if (found) {
      if (const uint32_t to = ctx.r7.u32)
        for (int i = 0; i < 4; ++i) GuestAt(base, to)[i] = uint8_t(index >> (24 - 8 * i));
      ctx.r3.u64 = found;
      return;
    }
  }
  for (const auto& [from, to] : MotionSwaps())
    if (id == from && y <= 1) {
      id = to, x = 0;
      ctx.r4.u64 = to;
      ctx.r5.u64 = 0;
    }
  const uint32_t banks = TestListWithBadBank(base, ctx.r3.u32), out = ctx.r7.u32;
  ctx.r3.u64 = banks;
  if (const uint32_t own = HctpWeaponX(base, banks, id, x); own != x) x = own, ctx.r5.u64 = own;  // (HCTP rooms only)
  // (a slot that can't be a bank - BankAt: the search over the good banks here instead of the game's, which read
  // past it and crashed every match; the bank logged once)
  uint32_t bad_bank = 0, bad_count = 0;
  if (const int bad = banks && !BankGuardOff() ? BadBankSlot(base, banks, &bad_bank, &bad_count) : -1; bad >= 0) {
    static std::mutex bmu;
    static std::vector<uint32_t> told;
    {
      std::lock_guard lock(bmu);
      if (told.size() < 16 && std::find(told.begin(), told.end(), bad_bank) == told.end()) {
        told.push_back(bad_bank);
        REXLOG_ERROR("[svr2011] motion banks: slot {} of list {:08X} isn't a motion bank (at {:08X}, count {}) - left out "
                     "of the search (a damaged pac's bank?)", bad, banks, bad_bank, bad_count);
      }
    }
    ctx.r3.u64 = FindInUnsortedBanks(base, banks, id << 16 | x << 8 | y, out, true);
  } else {
    __imp__sub_823941F8(ctx, base);
  }
  if (!ctx.r3.u32 && banks) {
    static const bool off = std::getenv("SVR2011_TEST_YMBS_SEARCH_OFF") != nullptr;  // (test aid: the game's search only)
    if (!off) ctx.r3.u64 = FindInUnsortedBanks(base, banks, id << 16 | x << 8 | y, out);
  }
  // A weapon's motions go by its grip (x = the settings table's type) and a match loads only some grips (plain matches
  // MOT/WEAT, Extreme Rules MOT/WEAP): none for a sack in a plain match (a107ed), a fire extinguisher or dumbbell in
  // Extreme Rules; and no bank has the pull from under the ring (15481) for a drink cup, dumbbell, baseball bat or tire
  // (d88915). With no motion the wrestler stood there until someone hit him. Those play the steel chair's (grip 3, in
  // every match): the game's own weapons' probes for motions they don't have stay misses.
  // The bat, dumbbell, fire extinguisher and tire first have sets of their own that keep them in the hand
  // (weapon_grips.h); of those the chair's are left for what a set doesn't have. The tire's is only its weapon tracks:
  // they go with the chair's bodies, so where the match has the chair's.
  static const bool grip_off = std::getenv("SVR2011_TEST_GRIP_FALLBACK_OFF") != nullptr;
  if (!ctx.r3.u32 && banks && out && !grip_off && x >= 2 && x <= 63 && x != 3 && id >= 14000 && id < 16000 &&
      (y <= 1 || svr2011::WeaponGripType(x))) {
    auto find = [&](uint32_t want_id, uint32_t want_x, uint32_t want_y, uint32_t want_out) {
      ctx.r3.u64 = banks, ctx.r4.u64 = want_id, ctx.r5.u64 = want_x, ctx.r6.u64 = want_y, ctx.r7.u64 = want_out;
      __imp__sub_823941F8(ctx, base);
      return ctx.r3.u32;
    };
    if (BadBankSlot(base, banks) < 0 && (id == 15481 || !find(15080, x, 0, out))) {
      uint32_t index = 0;
      const uint32_t own = svr2011::FindWeaponGrip(id, x, y, &index);
      const bool chair = (y <= 1 || (own && x == 41)) && find(id, 3, y, out);
      if (own && (x != 41 || chair)) {
        ctx.r3.u64 = own;
        svrfmt::Wr32(GuestAt(base, out), index);
        static std::atomic<uint64_t> told{0};
        if (!(told.fetch_or(1ull << x) >> x & 1))
          REXLOG_INFO("[svr2011] weapons: no motion {} for grip {} in this match - its own set's (weapon grips)", id, x);
      } else if (chair) {
        static std::atomic<uint64_t> told{0};
        if (!(told.fetch_or(1ull << x) >> x & 1))
          REXLOG_INFO("[svr2011] weapons: no motion {} for grip {} in this match - the steel chair's instead", id, x);
      }
    } else {
      ctx.r3.u64 = 0;
    }
    ctx.r4.u64 = id, ctx.r5.u64 = x, ctx.r6.u64 = y, ctx.r7.u64 = out;
  }
  if (banks && y <= 1) svr2011::MatchBoxMotionLooked(id, ctx.r3.u32 != 0);  // (a body track found or not: match_box.h)
  // Test aid: SVR2011_TEST_BANK_DUMP=<id>[,<id>] - at a lookup of that id (x 0, y 0), once per id and bank
  // list: each bank in the list (its slot, magic, count, first / last key, whether the key is in its directory)
  static const std::vector<uint32_t> dump_ids = [] {
    std::vector<uint32_t> v;
    if (const char* e = std::getenv("SVR2011_TEST_BANK_DUMP"))
      for (const char* q = e; *q;) {
        if (const long n = std::strtol(q, nullptr, 10); n > 0) v.push_back(uint32_t(n));
        while (*q && *q != ',') ++q;
        if (*q == ',') ++q;
      }
    return v;
  }();
  if (!dump_ids.empty() && x == 0 && y == 0 && banks &&
      std::find(dump_ids.begin(), dump_ids.end(), id) != dump_ids.end()) {
    static std::mutex dmu;
    static std::vector<uint64_t> dumped;
    std::lock_guard lock(dmu);
    if (std::find(dumped.begin(), dumped.end(), uint64_t(id) << 32 | banks) == dumped.end()) {
      dumped.push_back(uint64_t(id) << 32 | banks);
      const uint32_t key = id << 16;
      std::string s;
      for (uint32_t k = 0; k < 68; ++k) {
        uint32_t b = Rd32(GuestAt(base, banks + 4 * k));
        if (!b) continue;
        const uint32_t magic = Rd32(GuestAt(base, b));
        if (magic != 0x734B4D59 && magic != 0x73424D59) b -= 16;
        const uint32_t count = Rd32(GuestAt(base, b + 272));
        if (!count || count > 20000) {
          s += fmt::format(" [{} {:08X} count {}]", k, b, count);
          continue;
        }
        const uint8_t* e = GuestAt(base, b + 276);
        bool has = false;
        for (uint32_t i = 0; i < count && !has; ++i) has = Rd32(e + i * 16) == key;
        s += fmt::format(" [{} {:08X} {:08X} n {} {:08X}..{:08X}{}", k, b, Rd32(GuestAt(base, b)), count, Rd32(e),
                         Rd32(e + (count - 1) * 16), has ? " HAS" : "");
        if (Rd32(e) <= key && key <= Rd32(e + (count - 1) * 16)) {  // (the key's neighbours: where it would be)
          uint32_t at = 0;
          while (at < count && Rd32(e + at * 16) < key) ++at;
          s += fmt::format(" at {}:", at);
          for (uint32_t i = at >= 3 ? at - 3 : 0; i < count && i < at + 3; ++i)
            s += fmt::format(" {:08X}", Rd32(e + i * 16));
        }
        s += "]";
      }
      REXLOG_INFO("[svr2011] bank dump: {} x 0 y 0 {} - list {:08X}:{}", id, ctx.r3.u32 ? "found" : "NOT FOUND", banks, s);
      if (const uint32_t b0 = Rd32(GuestAt(base, banks)); b0 && std::getenv("SVR2011_TEST_BANK_KEYS")) {  // (bank 0's keys, all)
        uint32_t b = b0;
        if (Rd32(GuestAt(base, b)) != 0x734B4D59 && Rd32(GuestAt(base, b)) != 0x73424D59) b -= 16;
        const uint32_t count = std::min<uint32_t>(Rd32(GuestAt(base, b + 272)), 20000);
        std::string keys;
        for (uint32_t i = 0; i < count; ++i) keys += fmt::format(" {:08X}", Rd32(GuestAt(base, b + 276) + i * 16));
        REXLOG_INFO("[svr2011] bank keys: {:08X} n {}:{}", b, count, keys);
      }
    }
  }
  static const bool all = [] { const char* e = std::getenv("SVR2011_TEST_MOVE_LOG"); return e && !std::strcmp(e, "all"); }();
  if (all) {  // (SVR2011_TEST_MOVE_LOG=all: every lookup once, found or not)
    static std::mutex amu;
    static std::vector<uint32_t> atold;
    const uint32_t k = id << 16 | x << 8 | y;
    std::lock_guard lock(amu);
    if (std::find(atold.begin(), atold.end(), k) == atold.end()) {
      atold.push_back(k);
      REXLOG_INFO("[svr2011] move log: lookup {} x {} y {} {}", id, x, y, ctx.r3.u32 ? "found" : "NOT FOUND");
    }
    return;
  }
  // (SVR2011_TEST_MOVE_LOG=missing: every body-track motion - y 0 / 1 - no
  // loaded bank has, for any id: a move that snaps instead of playing)
  static const bool missing = [] { const char* e = std::getenv("SVR2011_TEST_MOVE_LOG"); return e && !std::strcmp(e, "missing"); }();
  if (missing ? (ctx.r3.u32 || y > 1) : (ids.empty() || std::find(ids.begin(), ids.end(), id) == ids.end())) return;
  static std::mutex mu;
  static std::vector<uint64_t> told;
  const uint64_t k = uint64_t(id) << 17 | x << 9 | y << 1 | (ctx.r3.u32 ? 1 : 0);
  std::lock_guard lock(mu);
  if (std::find(told.begin(), told.end(), k) != told.end()) return;
  told.push_back(k);
  REXLOG_INFO("[svr2011] move log: motion {} x {} y {} {}", id, x, y, ctx.r3.u32 ? "found" : "NOT FOUND");
}
namespace svr2011 {
bool LoaderCacheForcedFull(uint32_t size);   // (model_mem.cpp)
uint32_t LoaderCacheFallback(uint8_t* base, uint32_t size);  // (model_mem.cpp)
}  // namespace svr2011
// (with SVR2011_TEST_MOVE_LOG: allocations that fail, and what sub_8258EB90
// - a data file read into memory - asked for)
REX_EXTERN(__imp__sub_8269BBA0);
REX_HOOK_RAW(sub_8269BBA0) {
  const uint32_t size = ctx.r3.u32, lr = uint32_t(ctx.lr);
  // The file loader's cache (sub_826BA928's retry loop, model_mem.cpp): a file that never fits takes the fallback
  // memory instead of retrying forever (the 21 Oct hang after the entrances).
  if (lr == 0x826BA9A8) {
    if (svr2011::LoaderCacheForcedFull(size))
      ctx.r3.u64 = 0;
    else
      __imp__sub_8269BBA0(ctx, base);
    if (!ctx.r3.u32) ctx.r3.u64 = svr2011::LoaderCacheFallback(base, size);
    return;
  }
  __imp__sub_8269BBA0(ctx, base);
  // The motion buffer of heap 42 (a match's 34/36 MB, sub_821636D8 - and sub_82164050's; CREATE A MOVE-SET's 43 MB, sub_82389350): heap 42
  // full and the physical fallback (sub_8269A8D8's hook) without room either - the 0 went to the motion reader, which
  // wrote to it (report 3e2958: a Fatal 4-Way after CAM visits, lr 821638F4). Only the CPU reads motions: the virtual
  // fallback, given back by the delete hook. Test aid SVR2011_TEST_MOTION_BUFFER_FAIL=1: the heap's answer is 0.
  if (lr == 0x82163740 || lr == 0x821640F4 || lr == 0x823893D0) {
    static const bool fail = std::getenv("SVR2011_TEST_MOTION_BUFFER_FAIL") != nullptr;
    if (fail && ctx.r3.u32) {  // (the heap's block given back first)
      PPCContext c = ctx;
      sub_8269B2D0(c, base);
      ctx.r3.u64 = 0;
    }
    if (!ctx.r3.u32 && size) {
      ctx.r3.u64 = svr2011::FallbackBlock(size, true, 0x1000);
      REXLOG_WARN("[svr2011] motion buffer: heap 42 has no {:.1f} MB for {} - {}", size / 1048576.0,
                  lr != 0x823893D0 ? "the match's motions" : "CREATE A MOVE-SET's motions",
                  ctx.r3.u32 ? fmt::format("from the virtual fallback memory, at {:08X}", ctx.r3.u32)
                             : std::string("no fallback memory either (the game's own failure follows)"));
    }
    // (CREATE A MOVE-SET's block grown for the packs' menu motions, cam_mod_moves.cpp - neither heap 42 nor the
    // fallback has that much, a phone with 3-4 GB: the game's own 43 MB, its copies cut by the guard)
    if (!ctx.r3.u32 && lr == 0x823893D0 && size > svr2011::kCamBlockBytes) {
      PPCContext c = ctx;
      c.r3.u64 = svr2011::kCamBlockBytes;
      __imp__sub_8269BBA0(c, base);
      ctx.r3.u64 = c.r3.u32 ? c.r3.u32 : svr2011::FallbackBlock(svr2011::kCamBlockBytes, true, 0x1000);
      if (ctx.r3.u32) svr2011::CamBlockShrunk(svr2011::kCamBlockBytes);
      REXLOG_ERROR("[svr2011] motion buffer: no room anywhere for CREATE A MOVE-SET's grown block ({:.1f} MB) - {}",
                   size / 1048576.0,
                   ctx.r3.u32 ? std::string("the game's own 43 MB instead: menu pages past it preview fewer moves")
                              : std::string("nor for the game's own 43 MB"));
    }
    return;
  }
  // Big models: a wrestler's model heap full copying its blood overlays (sub_826B6BA8; 2K17 Asuka crashed there) -
  // the block from the fallback memory, given back by the delete hook (CawHeapFree, frame_rate.cpp)
  if (!ctx.r3.u32 && size && lr == 0x826B6C4C && svr2011::BigModelMemory())
    if (const uint32_t p = svr2011::FallbackBlock(size)) {
      ctx.r3.u64 = p;
      static int told = 0;
      if (told++ < 3) REXLOG_INFO("[svr2011] model memory: a model heap full - {} bytes from the fallback memory", size);
    }
  // (the stage's heap full - an arena with more 3D detail than the game's own: caw_limits.h kStageHeap; new takes
  // its heap's blocks without sub_8269A8D8, whose hook does the same)
  if (!ctx.r3.u32 && size && svr2011::BigModelMemory()) {
    const auto saved = ctx;
    sub_8269A478(ctx, base);
    const uint32_t heap = ctx.r3.u32;
    ctx = saved;
    if (heap == svr2011::kStageHeap)
      if (const uint32_t p = svr2011::FallbackBlock(size, true)) {
        ctx.r3.u64 = p;
        static int told = 0;
        if (told++ < 5 || told % 200 == 0)
          REXLOG_INFO("[svr2011] model memory: the stage's heap ({}) full - new {} bytes from the fallback memory ({} "
                      "so)", heap, size, told);
      }
  }
  if (!MoveLogIds().empty() && !ctx.r3.u32) REXLOG_WARN("[svr2011] move log: alloc {} bytes failed (lr {:08X})", size, lr);
  if (svr2011::MemTraceOn() && ctx.r3.u32) {  // (test aid: mem_trace.h - which heap gave it)
    const auto saved = ctx;
    sub_8269A478(ctx, base);
    const uint32_t heap = ctx.r3.u32;
    ctx = saved;
    svr2011::MemTraceNew(ctx.r3.u32, size, heap, lr);
  }
}
REX_EXTERN(__imp__sub_8258EB90);
REX_HOOK_RAW(sub_8258EB90) {
  if (!MoveLogIds().empty()) REXLOG_INFO("[svr2011] move log: data read {:08X} size {}", ctx.r3.u32, ctx.r4.u32);
  __imp__sub_8258EB90(ctx, base);
}

// Test aid (SVR2011_TEST_MOVE_LOG set): the per-superstar match bank's move id
// list (sub_8224D8C8(obj): u32 ids at obj+116, sorted, up to 267 read, 32767
// closing it) - how full it is.
REX_EXTERN(__imp__sub_8224CFD0);
REX_HOOK_RAW(sub_8224CFD0) {
  static const bool on = std::getenv("SVR2011_TEST_MOVE_LOG") != nullptr;
  if (on) {
    const uint32_t obj = ctx.r3.u32;
    __imp__sub_8224CFD0(ctx, base);
    uint32_t n = 0, last = 0, end = 0;
    for (; n < 400; ++n) {
      const uint32_t v = Rd32(base + obj + 116 + 4 * n);
      if (v == 32767) { end = 1; break; }
      if (v == 0xDEADBEEF) break;
      last = v;
    }
    REXLOG_INFO("[svr2011] move log: match bank id list {} entries{} (last {}), read limit 267", n,
                end ? " + 32767" : " (no 32767)", last);
    return;
  }
  __imp__sub_8224CFD0(ctx, base);
}
