// Superstar mods named in the save while they are away (universe_ids.h; reports 094236 / d28ee2). The decisions are
// universe_ids_core.h's (tested without the game: tools/dev/test_universe_ids.cpp); this is the game's side - its
// memory, the files, the hooks' timing.

#include "universe_ids.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/hook.h>
#include <rex/logging.h>

#include "big_roster.h"
#include "superstar_mods.h"
#include "title_rows_core.h"
#include "universe_ids_core.h"

REXCVAR_DECLARE(bool, per_mod_saves);
REX_EXTERN(sub_828B6948);
REX_EXTERN(__imp__sub_825B7E00);

namespace svr2011 {
namespace {

namespace fs = std::filesystem;

constexpr uint32_t kSavePtr = 0x82E407B4;
constexpr int kLateWatchFrames = 600;  // (~10 s: the loader writes block B - the title holders - after the load hook)
constexpr int kBootFrames = 300;       // (a save in memory this long with no load hook seen: the boot load)

uint32_t Rd32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }

std::mutex g_mutex;
std::vector<ids::Unit> g_units;
ids::IdLines g_kept;  // (Plan::kept - written back into mod_ids.txt while their fields hold the same ids)
int g_late_frames = 0, g_boot_frames = 0;
bool g_snap_lines_stale = false;  // (mod_ids.txt written since new titles' snapshot read it)
bool g_hook_seen = false, g_boot_done = false;

fs::path UniverseDir() {
  const fs::path d = SuperstarModsSavesDir();
  return d.empty() ? fs::path() : d / ".universe";
}

std::string ReadText(const fs::path& f) {
  std::ifstream in(f, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

// The mod pool's ids no mod holds this run: Saves\.universe\pool_placeholders.bin (superstar_mods.cpp's
// KeepPoolPlaceholders: "SVRPOOL2", u32 sizes x 3, u32 offsets x 3, u32 count, then per entry u16 id, u16 index and
// the bytes; little-endian).
std::set<uint32_t> EmptyPoolIds() {
  std::set<uint32_t> out;
  const std::string s = UniverseDir().empty() ? std::string() : ReadText(UniverseDir() / "pool_placeholders.bin");
  if (s.size() < 36 || s.compare(0, 8, "SVRPOOL2")) return out;
  auto u32 = [&](size_t at) { uint32_t v; std::memcpy(&v, s.data() + at, 4); return v; };
  const size_t each = 4 + size_t(u32(8)) + u32(12) + u32(16);
  const uint32_t n = u32(32);
  for (size_t i = 0, at = 36; i < n && at + each <= s.size(); ++i, at += each) {
    const uint32_t id = uint8_t(s[at]) | uint32_t(uint8_t(s[at + 1])) << 8;
    if (SuperstarModFolder(id).empty()) out.insert(id);
  }
  return out;
}

// A card's stand-in for an away mod: its manifest's base= while the folder is there (off, Start Without Mods), else
// the base mod_ids.txt kept for it when it was installed (a deleted mod); a stock superstar with a record (not a mod
// slot). The mod's gender is its base body's: a mod is made
// on its base's model, and manifests keep no gender of their own - so the base is the same gender by construction.
uint32_t StandIn(uint8_t* base, const std::string& folder, uint32_t line_base) {
  if (folder.empty()) return 0;
  std::ifstream in(rex::filesystem::GetExecutableFolder() / "Mods" / "Superstars" / folder / "manifest.txt");
  uint32_t b = 0;
  for (std::string l; std::getline(in, l);)
    if (l.rfind("base=", 0) == 0) b = uint32_t(std::strtoul(l.c_str() + 5, nullptr, 10));
  if (!b) b = line_base;  // (the folder gone: the base its line kept)
  if (!b || b >= ids::kNobody || !SuperstarModFolder(b).empty()) return 0;
  const uint32_t si = RosterIndex(base, b);
  if (si >= 512) return 0;
  const uint8_t* r = base + RosterEntry(0x82E407C0, 260, si);  // (the roster record: its full name at +34)
  return r[34] ? b : 0;
}

ids::World ThisRun(uint8_t* base) {
  ids::World w;
  w.stand_in = [base](const std::string& folder, uint32_t line_base) { return StandIn(base, folder, line_base); };
  w.base_at = [](uint32_t id) { return SuperstarModBase(id); };
  w.folder_at = [](uint32_t id) { return IsOnlineTempSuperstar(id) ? std::string() : SuperstarModFolder(id); };
  w.id_of = [](const std::string& f) { return SuperstarModIdOf(f); };
  w.empty_pool = [] { return EmptyPoolIds(); };
  return w;  // (Mods\Superstars missing, unreadable or empty: an ordinary run with no mods - ids::ModsFolderNote)
}

// The pass over a loaded save (the lock held).
void Apply(uint8_t* base, const char* from) {
  g_units.clear(), g_kept.clear();
  g_snap_lines_stale = true;
  const uint32_t save = Rd32(base + kSavePtr);
  if (!save || REXCVAR_GET(per_mod_saves)) return;
  const fs::path dir = UniverseDir();
  const ids::IdLines lines = dir.empty() ? ids::IdLines() : ids::ParseIds(ReadText(dir / "mod_ids.txt"));
  {  // (the folder as this run finds it - a note only: the pass is an ordinary one either way)
    std::error_code ec;
    const fs::path mods = rex::filesystem::GetExecutableFolder() / "Mods" / "Superstars";
    const bool there = fs::is_directory(mods, ec);
    bool readable = true;
    if (there) {
      for (fs::directory_iterator it(mods, ec), end; !ec && it != end; it.increment(ec)) {}
      readable = !ec;
    }
    const std::string note = ids::ModsFolderNote(there, readable);
    if (!note.empty()) REXLOG_INFO("[svr2011] universe ids: {} - an ordinary pass, no mod from it ({})", note, from);
  }
  // (the title holders are in the part the loader writes after the load hook - block B: at the hook the image still
  // has the start's champions, so they are read from the file, as refs.bin does; LateWrite keeps them ours after)
  std::vector<uint8_t> view(base + save, base + save + ids::kImageSize);
  const fs::path saves = SuperstarModsSavesDir();
  const std::string file = saves.empty() ? std::string() : ReadText(saves / "SaveData.dat");
  if (file.size() >= ids::kHolders + ids::kTitles * 4 + 0x18)
    std::memcpy(view.data() + ids::kHolders, file.data() + ids::kHolders + 0x18, ids::kTitles * 4);
  else REXLOG_WARN("[svr2011] universe ids: SaveData.dat not read - the title holders as memory has them ({})", from);
  ids::Plan plan = ids::MakePlan(view.data(), lines, ThisRun(base));
  g_kept = std::move(plan.kept);
  for (const std::string& l : plan.log)
    if (plan.blocked) REXLOG_WARN("[svr2011] universe ids: {} ({})", l, from);
    else REXLOG_INFO("[svr2011] universe ids: {}", l);
  if (plan.blocked) return;
  if (plan.units.empty()) {
    REXLOG_INFO("[svr2011] universe ids: {} - every mod the save names is here", from);
    return;
  }
  ids::PutUnits(base + save, plan.units);
  g_units = std::move(plan.units);
  g_late_frames = kLateWatchFrames;
  REXLOG_INFO("[svr2011] universe ids: {} - {} field(s) follow their mod to a new id, {} away, {} empty slot(s); cards: {} "
              "stand-in(s), {} left as they are; {} part(s) of the save changed while playing",
              from, plan.moved, plan.away, plan.emptied, plan.stood_in, plan.cards_left, g_units.size());
}

void WriteIds(const std::string& text, int lines) {
  const fs::path dir = UniverseDir();
  if (dir.empty()) return;
  std::error_code ec;
  fs::create_directories(dir, ec);
  const fs::path f = dir / "mod_ids.txt", tmp = dir / "mod_ids.txt.tmp";
  {
    std::ofstream o(tmp, std::ios::binary | std::ios::trunc);
    o << text;
    if (!o) {
      REXLOG_WARN("[svr2011] universe ids: mod_ids.txt could not be written");
      return;
    }
  }
  fs::rename(tmp, f, ec);
  g_snap_lines_stale = true;  // (new titles' snapshot reads it again)
  if (ec) REXLOG_WARN("[svr2011] universe ids: mod_ids.txt could not be put in place ({})", ec.message());
  else REXLOG_INFO("[svr2011] universe ids: mod_ids.txt written - {} field(s) name a mod", lines);
}

}  // namespace

void UniverseModIdsLoaded(uint8_t* base) {
  std::lock_guard lock(g_mutex);
  g_hook_seen = true;
  Apply(base, "save loaded");
}

void UniverseModIdsForSave(uint8_t* base, bool saving) {
  // (never in the save's way: anything unexpected leaves the save as the game builds it)
  try {
    std::lock_guard lock(g_mutex);
    if (REXCVAR_GET(per_mod_saves)) return;
    const uint32_t save = Rd32(base + kSavePtr);
    if (!save) return;
    if (saving) {
      std::vector<std::string> log;
      const int n = ids::BeforeSave(base + save, g_units, log);
      for (const std::string& l : log) REXLOG_INFO("[svr2011] universe ids: {}", l);
      int lines = 0;
      const std::string text = ids::IdsText(base + save, g_units, ThisRun(base), &lines, &g_kept);
      WriteIds(text, lines);
      if (n) REXLOG_INFO("[svr2011] universe ids: the save gets the original values of {} part(s) (their mods are away)", n);
      return;
    }
    if (const int bad = ids::AfterSave(base + save, g_units))
      REXLOG_WARN("[svr2011] universe ids: {} part(s) did not take \"nobody\" again after the save", bad);
  } catch (const std::exception& e) {
    REXLOG_WARN("[svr2011] universe ids: around the save - {} (the save written as the game built it)", e.what());
  }
}

namespace {
// What this run has, for new titles' asks (title_new.cpp: up to 66 cards a pass): Mods\Superstars and the mod pool's
// empty slots don't change during a run - read once; mod_ids.txt until this file writes it again (g_lines_stale).
struct Snapshot {
  bool run_read = false;
  ids::World world;
  std::set<uint32_t> empty_pool;
  bool lines_read = false;
  ids::IdLines lines;
};
Snapshot g_snap;
const Snapshot& Snap(uint8_t* base) {  // (g_mutex held)
  if (!g_snap.run_read) {
    g_snap.world = ThisRun(base), g_snap.empty_pool = EmptyPoolIds(), g_snap.run_read = true;
    g_snap.world.stand_in = nullptr, g_snap.world.base_at = nullptr;  // (only what CardAway asks: no lambda holding a base)
  }
  if (g_snap_lines_stale) g_snap.lines_read = false, g_snap_lines_stale = false;
  if (!g_snap.lines_read) {
    const fs::path dir = UniverseDir();
    g_snap.lines = dir.empty() ? ids::IdLines() : ids::ParseIds(ReadText(dir / "mod_ids.txt"));
    g_snap.lines_read = true;
  }
  return g_snap;
}
}  // namespace

bool UniverseCardHasAwayMod(uint8_t* base, uint32_t card, std::vector<uint8_t>* sig) {
  std::lock_guard lock(g_mutex);
  const uint32_t save = Rd32(base + kSavePtr);
  if (!save || card < ids::kCards || card + 88 > ids::kList) return false;
  if (sig) *sig = title_rows::CardSig(base + save, card, g_units);
  if (REXCVAR_GET(per_mod_saves)) return false;
  const Snapshot& s = Snap(base);
  return title_rows::CardAway(base + save, card, g_units, s.lines, s.world, s.empty_pool);
}

bool UniverseIdIsAwayMod(uint32_t id) {
  if (id >= ids::kNobody || REXCVAR_GET(per_mod_saves)) return false;
  if (!SuperstarModFolder(id).empty()) return false;  // (a mod is there at that id now)
  std::lock_guard lock(g_mutex);
  const Snapshot& s = Snap(nullptr);
  if (s.empty_pool.count(id)) return true;
  for (const auto& [off, line] : s.lines)
    if (line.first == id && !line.second.empty()) return true;
  return false;
}

void UniverseModIdsTick(uint8_t* base) {
  std::lock_guard lock(g_mutex);
  const uint32_t save = Rd32(base + kSavePtr);
  if (!save) {
    g_boot_frames = 0;
    return;
  }
  // the boot load has no hook (superstar_mods.cpp OnlineTempForSave's note): a save in memory a while, no hook seen
  if (!g_hook_seen && !g_boot_done && ++g_boot_frames >= kBootFrames) {
    g_boot_done = true;
    Apply(base, "the save of the start");
  }
  if (g_late_frames > 0) {
    --g_late_frames;
    if (const int n = ids::LateWrite(base + save, g_units))
      REXLOG_INFO("[svr2011] universe ids: {} part(s) set again after the load's late write", n);
  }
}

}  // namespace svr2011

// A card's result reads each person's overall rating: sub_825B7E00(id) = sub_828B7950(sub_828B6948(id)) - the rating
// from the roster record, 1-100 - with no check for a missing record (a person with none: a crash reading near 0, lr
// 825B7E14; game test, ids\proof\crash_off). Its callers: sub_825B10B8 (which of two is rated higher), sub_825B0F50
// (ratings kept in a list), sub_825B11D8 (two ratings within 2 of each other), sub_825B1A70 (winner and loser 10 or
// more apart: an upset) - reached from the hub's simulation (sub_825B5600), the after-match pass (sub_825B4E38) for
// simulated and played matches, and sub_825B5700. With no record the guard answers 75, one fixed middle rating (a
// value that changed with the session would make the same card come out differently from run to run; 50 sat below
// nearly the whole roster). With a record it is the game's own function, and its answer is counted - a line with the
// spread every 200 answers, to check the middle against the roster's real one.
REX_HOOK_RAW(sub_825B7E00) {
  const uint32_t id = ctx.r3.u32;
  PPCContext c = ctx;
  c.r1.u64 = ctx.r1.u64 - 96;  // (as the function's own frame)
  c.lr = 0;
  sub_828B6948(c, base);
  static std::mutex m;
  static std::array<uint32_t, 101> seen{};  // (how many real answers of each rating, 0-100)
  static uint32_t total = 0;
  static std::set<uint32_t> told;
  if (c.r3.u32) {
    __imp__sub_825B7E00(ctx, base);
    std::lock_guard lock(m);
    ++seen[std::min<uint32_t>(ctx.r3.u32, 100)];
    if (++total % 200 == 0) {
      uint32_t lo = 100, hi = 0, acc = 0, mid = 0;
      for (uint32_t r = 0; r <= 100; ++r)
        if (seen[r]) lo = std::min(lo, r), hi = std::max(hi, r);
      for (uint32_t r = 0; r <= 100 && !mid; ++r)
        if ((acc += seen[r]) * 2 >= total) mid = r;
      REXLOG_INFO("[svr2011] universe ids: match results' ratings so far - {} answers, {}-{}, middle {}", total, lo, hi, mid);
    }
    return;
  }
  constexpr uint32_t kMid = 75;  // (a fixed middle: the same card comes out the same in every session - Main)
  {
    std::lock_guard lock(m);
    if (told.insert(id).second)
      REXLOG_WARN("[svr2011] universe ids: a match result asked for superstar id {} - no roster record: rating {} used (sub_825B7E00 guard)", id, kMid);
  }
  ctx.r3.u64 = kMid;
}
