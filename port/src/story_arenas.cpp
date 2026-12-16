// WWE SmackDown vs. Raw 2011 - arena mods in Story Designer's matches (suggestion 04749e).
//
// A story's match (a moment, story_mods.cpp has the file's layout) keeps its match type at +0 and its arena at +2, u16s.
// Its ARENA row opens the game's own SELECT ARENA, so arena_mods.cpp's pages were there - but only the tile's stock
// number was kept, and the mod picked last played in whatever came next.
//
// The mod is kept in the moment itself: a tag, u16 at +366. The game makes those two bytes zero when it makes a match
// (sub_82627950: a field of their own between +365 and +368), never reads them, counts them in the moment's sum
// (sub_82626D40: 644 bytes) and copies them with the moment - so a copy, a move, a saved file, 2.2.7 and older carry the
// tag, and a deleted moment or a new match type (it starts the match anew, in its show's arena) clears it. +2 gets the arena the mod was made from: what plays without
// the mod, and in a game without this.
//
// The tag is a hash of the mod's folder name, never 0, so the same mod has the same tag on every PC and phone.
// Saves\.universe\story_arenas.txt, "<tag> <arena> <folder>" a line, keeps which is which: two folders with one hash
// (the second gets the next free number), and the arena +2 must still hold - a game without this that changed the arena
// left the old tag in. A tag not in the file is looked for among the mods installed (the file lost, a story from
// another device). Limit: a clash settled here isn't known to another device.
// A mod that is gone or switched off: the arena at +2 plays, the tag stays, so it is back when the mod is.
//
// Before the first tag: every story file without one is copied to Saves\.universe\story_backups. A copy is only ever
// replaced by a file without tags; if it can't be made, the mod isn't put in and a notice says so.

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/memory.h>
#include <rex/ppc.h>
#include <rex/runtime.h>

#include "generated/default/svr2011_init.h"
#include "arena_mods.h"
#include "story_designer.h"
#include "superstar_mods.h"
#include "../modmaker/svrfmt/bytes.h"

namespace fs = std::filesystem;

REX_EXTERN(sub_82649E88);  // () -> the moment being edited
REX_EXTERN(sub_8262A670);  // (story) -> the moment being played
REX_EXTERN(sub_828B5558);  // (arena, match type) -> may be played there

namespace {

constexpr uint32_t kMatchType = 0, kArena = 2, kTag = 366;  // (in a match moment)
constexpr size_t kStorySize = 7130260;
constexpr uint32_t kMoments = 0x4E98, kMomentSize = 4056, kMomentCount = 500;

uint32_t Rd16(const uint8_t* p) { return uint32_t(p[0]) << 8 | p[1]; }
uint32_t Rd32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
void Wr16(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 8), p[1] = uint8_t(v); }

template <class F>
uint32_t Call(PPCContext& ctx, uint8_t* base, F fn, uint32_t r3 = 0, uint32_t r4 = 0) {
  PPCContext c = ctx;
  c.r1.u64 = ctx.r1.u32 - 0x400;
  c.r3.u64 = r3, c.r4.u64 = r4;
  fn(c, base);
  return c.r3.u32;
}

// -- the tags
struct Known {
  uint32_t tag;
  int arena;
  std::string folder;
};
std::vector<Known> g_known;
bool g_read = false;

fs::path KnownFile() { return svr2011::SuperstarModsSavesDir() / ".universe" / "story_arenas.txt"; }

void ReadKnown() {
  if (g_read) return;
  g_read = true;
  if (FILE* f = std::fopen(KnownFile().string().c_str(), "rb")) {
    char line[700];
    while (std::fgets(line, sizeof line, f)) {
      unsigned tag = 0;
      int arena = 0;
      char folder[512] = {};
      if (std::sscanf(line, "%x\t%d\t%511[^\t\r\n]", &tag, &arena, folder) == 3 && tag && tag < 0x10000)
        g_known.push_back({tag, arena, folder});
    }
    std::fclose(f);
  }
}

void WriteKnown() {
  std::error_code ec;
  const fs::path to = KnownFile(), part = fs::path(to).concat(".tmp");
  fs::create_directories(to.parent_path(), ec);
  FILE* f = std::fopen(part.string().c_str(), "wb");
  if (!f) return;
  bool ok = true;
  for (const Known& k : g_known) ok &= std::fprintf(f, "%04X\t%d\t%s\n", k.tag, k.arena, k.folder.c_str()) > 0;
  ok &= std::fclose(f) == 0;
  if (ok) fs::rename(part, to, ec);
}

uint32_t HashOf(const std::string& folder) {
  uint32_t h = 2166136261u;
  for (const char c : folder) h = (h ^ uint8_t(std::tolower(uint8_t(c)))) * 16777619u;
  h = (h >> 16 ^ h) & 0xFFFF;
  return h ? h : 1;
}

void Keep(uint32_t tag, int arena, const std::string& folder) {
  for (const Known& k : g_known)
    if (k.tag == tag && k.arena == arena && k.folder == folder) return;
  g_known.push_back({tag, arena, folder});
  WriteKnown();
}

// The folder's tag (made when it has none), used on `arena`.
uint32_t TagFor(const std::string& folder, int arena) {
  ReadKnown();
  uint32_t tag = 0;
  for (const Known& k : g_known)
    if (k.folder == folder) tag = k.tag;
  if (!tag) {
    tag = HashOf(folder);
    const auto taken = [&] { return std::any_of(g_known.begin(), g_known.end(), [&](const Known& k) { return k.tag == tag; }); };
    while (taken()) tag = tag == 0xFFFF ? 1 : tag + 1;
  }
  Keep(tag, arena, folder);
  return tag;
}

// The mod a match's tag names, when +2 still holds the arena it was put in with ("": the arena at +2 plays).
std::string FolderOf(uint32_t tag, int arena) {
  if (!tag) return "";
  ReadKnown();
  bool known = false;
  std::string folder;
  for (const Known& k : g_known)
    if (k.tag == tag) {
      known = true;
      if (k.arena == arena) folder = k.folder;
    }
  if (!known)
    for (const std::string& f : svr2011::ArenaModFolders()) {
      if (HashOf(f) != tag || std::any_of(g_known.begin(), g_known.end(), [&](const Known& k) { return k.folder == f; })) continue;
      const int made_from = svr2011::ArenaModBase(f);
      if (made_from >= 0 && made_from != arena) return "";
      Keep(tag, arena, folder = f);
      REXLOG_INFO("[svr2011] story arenas: tag {:04X} not in the list - it is {} by its name", tag, f);
      break;
    }
  return svr2011::ArenaModName(folder).empty() ? std::string() : folder;
}

std::string ModOf(const uint8_t* moment) { return FolderOf(Rd16(moment + kTag), int(Rd16(moment + kArena))); }

// -- the stories' copies
bool Tagged(const svrfmt::Bytes& d) {
  for (uint32_t i = 0; i < kMomentCount; ++i) {
    const uint8_t* m = d.data() + kMoments + i * kMomentSize;
    if (Rd16(m - 6) != 0xFFFF && m[-8] == 0 && Rd16(m + kTag)) return true;
  }
  return false;
}

bool BackUpStories() {
  const fs::path saves = svr2011::SuperstarModsSavesDir(), to = saves / ".universe" / "story_backups";
  std::error_code ec;
  static std::map<std::string, fs::file_time_type> done;  // (looked at: a file not written since)
  for (const auto& e : fs::directory_iterator(saves, ec)) {
    const std::string n = e.path().filename().string();
    if (n.size() != 16 || n.compare(2, 14, "ScriptShow.sas") != 0) continue;
    std::error_code te;
    const auto t = fs::last_write_time(e.path(), te);
    if (!te && done.count(n) && done[n] == t) continue;
    svrfmt::Bytes d;
    if (!svrfmt::ReadFile(e.path().string(), d)) return false;
    if (d.size() == kStorySize && !Tagged(d)) {
      fs::create_directories(to, te);
      const fs::path copy = to / n, part = fs::path(copy).concat(".tmp");
      FILE* f = std::fopen(part.string().c_str(), "wb");
      if (!f) return false;
      bool ok = std::fwrite(d.data(), 1, d.size(), f) == d.size();
      ok &= std::fclose(f) == 0;
      if (ok) fs::rename(part, copy, te);
      if (!ok || te) return false;
      REXLOG_INFO("[svr2011] story arenas: {} copied to story_backups (no arena mod in it yet)", n);
    }
    done[n] = t;
  }
  return !ec;
}

// -- SELECT ARENA
constexpr uint32_t kPicker = 684, kPickerGrid = 44;  // (the match editor's: its SELECT ARENA; that one's grid)
uint32_t g_text = 0;  // (the ARENA row's text)

}  // namespace

// A match's editor goes to one of its screens (sub_82676308(editor, which)): its SELECT ARENA opens on the match's
// custom arena; gone again, nothing it pointed at stays for the story's scenes and previews.
REX_EXTERN(__imp__sub_82676308);
REX_HOOK_RAW(sub_82676308) {
  const uint32_t editor = ctx.r3.u32;
  __imp__sub_82676308(ctx, base);
  if (!editor) return;
  const uint32_t picker = Rd32(base + editor + kPicker);
  svr2011::SetStoryArena("", -1);
  if (!picker) return;
  if (const uint32_t moment = Call(ctx, base, sub_82649E88))
    if (const std::string folder = ModOf(base + moment); !folder.empty())
      svr2011::StoryArenaPicker(base, picker + kPickerGrid, folder);
}

// The picked tile's arena (sub_82477598(picker); SELECT ARENA of a match's own menu asks it too): for a story's match
// the arena the custom one was made from, its tag put in the match here - the rows are written right after.
REX_EXTERN(__imp__sub_82477598);
REX_HOOK_RAW(sub_82477598) {
  const bool story = uint32_t(ctx.lr) == 0x82676F28;  // (in sub_82676EC0)
  __imp__sub_82477598(ctx, base);
  if (!story) return;
  const uint32_t moment = Call(ctx, base, sub_82649E88);
  if (!moment) return;
  int tile = -1;
  const std::string folder = svr2011::ArenaModInUse(&tile);
  if (folder.empty()) {
    Wr16(base + moment + kTag, 0);
    return;
  }
  const uint32_t before = Rd16(base + moment + kArena);  // (not put in: the match keeps its arena)
  const int made_from = svr2011::ArenaModBase(folder), arena = made_from >= 0 ? made_from : tile;
  const std::string name = svr2011::ArenaModName(folder);
  if (!Call(ctx, base, sub_828B5558, uint32_t(arena), Rd16(base + moment + kMatchType))) {
    REXLOG_INFO("[svr2011] story arenas: {} - this match type can't be played in arena {}, the one it was made from", name, arena);
    svr2011::StoryNoticeText("THIS MATCH TYPE CAN'T BE PLAYED IN THAT ARENA");
    ctx.r3.u64 = before;
    return;
  }
  if (!BackUpStories()) {
    REXLOG_WARN("[svr2011] story arenas: the stories couldn't be copied to story_backups - {} not put in", name);
    svr2011::StoryNoticeText("YOUR STORIES COULDN'T BE BACKED UP - THE ARENA MOD WASN'T SET");
    ctx.r3.u64 = before;
    return;
  }
  const uint32_t tag = TagFor(folder, arena);
  Wr16(base + moment + kTag, tag);
  ctx.r3.u64 = uint32_t(arena);
  REXLOG_INFO("[svr2011] story arenas: {} picked for a match - tag {:04X}, arena {} (its tile {})", name, tag, arena, tile);
}

// The ARENA row's text (sub_828B59A8(arena) from the match editor's MATCH CONDITIONS): the custom arena's name.
REX_EXTERN(__imp__sub_828B59A8);
REX_HOOK_RAW(sub_828B59A8) {
  const bool row = uint32_t(ctx.lr) == 0x82677950;
  __imp__sub_828B59A8(ctx, base);
  if (!row) return;
  const uint32_t moment = Call(ctx, base, sub_82649E88);
  const std::string name = moment ? svr2011::ArenaModName(ModOf(base + moment)) : std::string();
  if (name.empty()) return;
  constexpr size_t kSize = 64;
  if (!g_text) g_text = rex::Runtime::instance()->memory()->SystemHeapAlloc(kSize);
  if (!g_text) return;
  size_t n = 0;
  for (; n + 1 < kSize && n < name.size(); ++n) base[g_text + n] = uint8_t(std::toupper(uint8_t(name[n])));
  base[g_text + n] = 0;
  ctx.r3.u64 = g_text;
}

// The arena of the story's current moment, set for the files read from here on (a scene: the game's arenas).
static void ArenaOfMoment(PPCContext& ctx, uint8_t* base, uint32_t story, const char* when) {
  const uint32_t moment = Call(ctx, base, sub_8262A670, story);
  const bool match = moment && base[moment - 8] == 0;
  const uint32_t tag = match ? Rd16(base + moment + kTag) : 0;
  const std::string folder = match ? ModOf(base + moment) : std::string();
  svr2011::SetStoryArena(folder, match ? int(Rd16(base + moment + kArena)) : -1);
  REXLOG_INFO("[svr2011] story arenas: {} - a {}, tag {:04X}: {}", when, match ? "match" : "scene", tag,
              folder.empty() ? std::string("the game's arena") : svr2011::ArenaModName(folder));
}

// A story plays a set of moments at a time - one match at most and the scenes around it. Its player loads them
// (sub_822FEBF0(player), a step at a time: +72 the step, +40 the story): step 0 asks for the arena's file of the set's
// first moment (+76 and +80 0 still), then comes back to step 0 for each moment that joins, nothing read for its arena.
REX_EXTERN(__imp__sub_822FEBF0);
REX_HOOK_RAW(sub_822FEBF0) {
  const uint32_t player = ctx.r3.u32;
  if (player && !Rd32(base + player + 72) && !Rd32(base + player + 76) && !Rd32(base + player + 80))
    if (const uint32_t story = Rd32(base + player + 40)) ArenaOfMoment(ctx, base, story, "a set loads");
  __imp__sub_822FEBF0(ctx, base);
}

// The story goes to its next moment (sub_8262A430(story, way)): in play, from a match's end (sub_8276C7A8) or a scene's
// (sub_82321D28) - that one's arena. The two other callers are the player's, reading ahead: sub_822FEBF0 takes the set's
// first moment again after it.
REX_EXTERN(__imp__sub_8262A430);
REX_HOOK_RAW(sub_8262A430) {
  const uint32_t story = ctx.r3.u32, from = uint32_t(ctx.lr);
  __imp__sub_8262A430(ctx, base);
  if (story && (from == 0x8276C810 || from == 0x82321F94)) ArenaOfMoment(ctx, base, story, "the next moment plays");
}
