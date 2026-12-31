// Create A Superstar: where the body sliders put a part's vertices, noted for the Mod Maker's clothing export.
//
// A clothing part is two models and a list (docs/CAW_PARTS.md): the shaping model (21xx) is the one the body sliders
// move, and sub_828F1050 copies its places into the drawn model (20xx), vertex by vertex, by the list's rows
// (mesh, 0, vertex). So when that copy runs, the shaping model in memory holds the part as it lies on the body of the
// moment [C asm sub_828F1050, sub_82700F28: model +20 -> meshes of 180 bytes, +104 -> vertex streams, 28 bytes a vertex].
//
// The Mod Maker shows a maker's own clothing on other bodies ("shape keys"). The numbers for that are the game's, so
// they come from the maker's own game: with the folder Mods\.convert there (the Mod Maker makes it), every such copy
// is read again here, and for each list the four most different bodies seen are kept - the tallest, the shortest, the
// widest and the narrowest for its height - and written to Mods\.convert\caw_body.txt a second after the last change.
// The maker opens CREATE A SUPERSTAR > BODY once and moves each slider to both ends; tools/caw_cloth.py reads the file.
// Without that folder nothing is read or written. Nothing here changes what the game does.
//
// caw_body.txt:  "caw_body 1", then for each list
//   list <hash of its rows, 16 hex> rows <n>
//   <mesh> <vertex>          n lines, a drawn vertex's source in the shaping model (-1 -1: none)
//   shape tall|short|wide|narrow
//   <x> <y> <z>              n lines, where the source vertex was (the game's axes; 0 0 0 with no source)
//   end
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <rex/filesystem.h>
#include <rex/hook.h>
#include <rex/logging.h>

#include "generated/default/svr2011_init.h"
#include "guest_mem.h"

namespace fs = std::filesystem;

namespace {

constexpr uint32_t kMaxRows = 20000;
constexpr size_t kMaxLists = 96;
const char* const kNames[4] = {"tall", "short", "wide", "narrow"};

struct Shape {
  bool set = false;
  float measure = 0.0f;
  std::vector<float> at;  // x y z a row
};
struct List {
  std::vector<int32_t> rows;  // mesh, vertex a row
  Shape shape[4];
};

// (never destroyed: the writer's thread may still run as the game closes)
std::mutex& g_lock = *new std::mutex;
std::map<uint64_t, List>& g_lists = *new std::map<uint64_t, List>;
std::chrono::steady_clock::time_point g_changed;
bool g_dirty = false;
std::atomic<bool> g_writer{false};

uint32_t Rd32(const uint8_t* base, uint32_t a) {
  const uint8_t* p = svr2011::GuestMem(base, a);
  return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}
float RdF(const uint8_t* base, uint32_t a) {
  const uint32_t v = Rd32(base, a);
  float f;
  std::memcpy(&f, &v, 4);
  return f;
}

fs::path Folder() {
  static const fs::path folder = rex::filesystem::GetExecutableFolder() / "Mods" / ".convert";
  return folder;
}

bool Wanted() {
  static const bool wanted = [] {
    std::error_code ec;
    return fs::is_directory(Folder(), ec);
  }();
  return wanted;
}

void Write() {
  std::string text = "caw_body 1\n";
  char line[96];
  {
    std::lock_guard lock(g_lock);
    for (const auto& [hash, l] : g_lists) {
      const size_t n = l.rows.size() / 2;
      std::snprintf(line, sizeof line, "list %016llx rows %zu\n", static_cast<unsigned long long>(hash), n);
      text += line;
      for (size_t i = 0; i < n; ++i) {
        std::snprintf(line, sizeof line, "%d %d\n", l.rows[2 * i], l.rows[2 * i + 1]);
        text += line;
      }
      for (int k = 0; k < 4; ++k) {
        if (!l.shape[k].set) continue;
        text += std::string("shape ") + kNames[k] + "\n";
        for (size_t i = 0; i < n; ++i) {
          std::snprintf(line, sizeof line, "%.5f %.5f %.5f\n", l.shape[k].at[3 * i], l.shape[k].at[3 * i + 1], l.shape[k].at[3 * i + 2]);
          text += line;
        }
      }
      text += "end\n";
    }
    g_dirty = false;
  }
  std::error_code ec;
  const fs::path to = Folder() / "caw_body.txt", part = Folder() / "caw_body.txt.new";
  bool ok;
  {  // (by the path itself: a game folder with letters outside the PC's code page has no narrow name)
    std::ofstream f(part, std::ios::binary | std::ios::trunc);
    f.write(text.data(), std::streamsize(text.size()));
    f.close();
    ok = bool(f);
  }
  if (ok) fs::rename(part, to, ec);
  if (!ok || ec) fs::remove(part, ec);
}

void Writer() {
  for (;;) {
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    bool due;
    {
      std::lock_guard lock(g_lock);
      due = g_dirty && std::chrono::steady_clock::now() - g_changed > std::chrono::seconds(1);
    }
    if (due) Write();
  }
}

// One copy, read again: rows and the shaping model's places. Kept where it is a body not seen before.
void Note(std::vector<int32_t>&& rows, std::vector<float>&& at) {
  const size_t n = rows.size() / 2;
  uint64_t hash = 1469598103934665603ull;
  float lo = 1e9f, hi = -1e9f;
  double around = 0.0, cx = 0.0, cz = 0.0;
  size_t placed = 0;
  for (size_t i = 0; i < n; ++i) {
    for (int k = 0; k < 2; ++k) hash = (hash ^ uint32_t(rows[2 * i + k])) * 1099511628211ull;
    if (rows[2 * i] < 0) continue;
    lo = std::min(lo, at[3 * i + 1]), hi = std::max(hi, at[3 * i + 1]);
    cx += at[3 * i], cz += at[3 * i + 2];
    ++placed;
  }
  if (placed < 16 || !(hi - lo > 0.01f)) return;
  cx /= double(placed), cz /= double(placed);
  for (size_t i = 0; i < n; ++i)
    if (rows[2 * i] >= 0) around += std::hypot(at[3 * i] - cx, at[3 * i + 2] - cz);
  // (how tall the part stands, and how far its vertices lie from its own upright axis for that height)
  const float tall = hi - lo, wide = float(around / double(placed)) / tall;
  const float measure[4] = {tall, -tall, wide, -wide};
  std::lock_guard lock(g_lock);
  auto it = g_lists.find(hash);
  if (it == g_lists.end()) {
    if (g_lists.size() >= kMaxLists) return;
    it = g_lists.emplace(hash, List{}).first;
    it->second.rows = std::move(rows);
    REXLOG_INFO("[svr2011] CAW body: list {:016x}, {} rows ({} lists)", hash, n, g_lists.size());
  } else if (it->second.rows.size() != 2 * n) {
    return;
  }
  for (int k = 0; k < 4; ++k) {
    Shape& s = it->second.shape[k];
    if (s.set && !(measure[k] > s.measure + 1e-4f)) continue;
    s.set = true, s.measure = measure[k], s.at = at;
    g_dirty = true;
    g_changed = std::chrono::steady_clock::now();
  }
  if (g_dirty && !g_writer.exchange(true)) std::thread(Writer).detach();
}

}  // namespace

REX_EXTERN(__imp__sub_828F1050);
REX_HOOK_RAW(sub_828F1050) {
  const uint32_t list = ctx.r3.u32, drawn = ctx.r4.u32, shaping = ctx.r5.u32;
  __imp__sub_828F1050(ctx, base);
  if (!Wanted() || !list || !drawn || !shaping) return;
  // The same walk again, as the game's: its own getters for the two models and its own step over the drawn model's
  // vertices (sub_82701128 / sub_82701148, on a piece of stack below the caller's), reading where it wrote.
  const auto saved = ctx;
  ctx.r1.u32 = saved.r1.u32 - 256;
  ctx.r3.u64 = shaping;
  ctx.ctr.u64 = Rd32(base, Rd32(base, shaping) + 52);
  REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
  const uint32_t from = ctx.r3.u32;
  ctx.r3.u64 = drawn;
  ctx.ctr.u64 = Rd32(base, Rd32(base, drawn) + 56);
  REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
  const uint32_t to = ctx.r3.u32, step = ctx.r1.u32 + 128, rows = Rd32(base, list + 12);
  std::vector<int32_t> row;
  std::vector<float> at;
  bool whole = from && to && rows;
  if (whole) {
    ctx.r3.u64 = step, ctx.r4.u64 = to;
    sub_82701128(ctx, base);
    const uint32_t meshes = Rd32(base, from + 20);
    for (uint32_t i = 0;; ++i) {
      if (i >= kMaxRows) {
        whole = false;
        break;
      }
      const uint32_t r = rows + 16 * i, mesh = Rd32(base, r), stream = Rd32(base, r + 4), vertex = Rd32(base, r + 8);
      if (mesh == 0xFFFFFFFFu) {
        row.insert(row.end(), {-1, -1});
        at.insert(at.end(), {0.0f, 0.0f, 0.0f});
      } else {
        if (mesh > 255 || stream > 15 || vertex > 0xFFFF) {  // (not a list as known: leave it)
          whole = false;
          break;
        }
        const uint32_t v = Rd32(base, Rd32(base, meshes + mesh * 180 + 104) + stream * 4) + vertex * 28;
        row.insert(row.end(), {int32_t(mesh), int32_t(vertex)});
        at.insert(at.end(), {RdF(base, v), RdF(base, v + 4), RdF(base, v + 8)});
      }
      ctx.r3.u64 = step;
      sub_82701148(ctx, base);
      if (!ctx.r3.s32) break;
    }
  }
  ctx = saved;
  if (whole) Note(std::move(row), std::move(at));
}
