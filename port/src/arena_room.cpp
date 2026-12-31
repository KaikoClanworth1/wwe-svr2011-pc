#include "arena_room.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <mutex>
#include <thread>

#include <rex/logging.h>
#include <rex/thread.h>

#include "../modmaker/svrfmt/arena.h"
#include "../modmaker/svrfmt/jboy.h"
#include "../modmaker/svrfmt/pac.h"

namespace svr2011 {
namespace {

// What a device takes. PC: measured (30-31 Dec, bg16 with its models repeated: docs/ARENA_LIMITS.md). Phones and the Switch: what the
// tools allowed until 2.3.0 - every arena made so far is under it, so none that played before is turned away.
struct Room {
  size_t points, corners, pieces;
  uint64_t file;
  size_t memory;
};
#if defined(__ANDROID__) || defined(__SWITCH__)
constexpr Room kRoom = {svrfmt::kMaxArenaVertsNew, svrfmt::kMaxArenaIndicesNew, svrfmt::kMaxArenaMeshesNew, uint64_t(24) << 20,
                       svrfmt::kArenaMemoryAny};
#else
constexpr Room kRoom = {svrfmt::kPcArenaVerts, svrfmt::kPcArenaIndices, svrfmt::kPcArenaMeshes, svrfmt::kPcArenaFile,
                       svrfmt::kArenaMemoryMax};
#endif

// (test aid SVR2011_TEST_ARENA_ROOM=<points>,<corners>,<pieces>,<MB>: a device that takes only that; 0 = as it is. "off": no limit)
const Room& DeviceRoom() {
  static const Room room = [] {
    Room r = kRoom;
    const char* v = std::getenv("SVR2011_TEST_ARENA_ROOM");
    if (!v || !*v) return r;
    if (std::string(v) == "off") return Room{SIZE_MAX, SIZE_MAX, SIZE_MAX, UINT64_MAX, SIZE_MAX};
    uint64_t n[4] = {};
    for (int i = 0; i < 4 && *v; ++i) {
      char* e = nullptr;
      n[i] = std::strtoull(v, &e, 10);
      if (e == v) break;
      v = *e ? e + 1 : e;
    }
    if (n[0]) r.points = size_t(n[0]);
    if (n[1]) r.corners = size_t(n[1]);
    if (n[2]) r.pieces = size_t(n[2]);
    if (n[3]) r.file = n[3] << 20;
    return r;
  }();
  return room;
}

// (under this a file can't hold more than any device takes: 3D detail packs to 20 bytes a point and more)
constexpr uint32_t kPictures = 0x190;  // (the stage's texture set: PACH id)
constexpr uint64_t kSmallFile = uint64_t(1) << 20;

struct Known {
  ArenaSize size;
  std::filesystem::file_time_type time;
  bool busy = false;
};
std::mutex g_mutex;
std::condition_variable g_done;
std::map<std::string, Known> g_known;

ArenaSize Measure(const std::string& path) {
  ArenaSize s;
  svrfmt::Bytes b;
  if (!svrfmt::ReadFile(path, b)) return s;
  s.file = b.size();
  svrfmt::Epac pac;
  if (!svrfmt::EpacRead(b, pac)) return s;
  b = {};
  for (auto& g : pac.groups) {
    if (g.type.rfind("STG", 0) != 0) continue;
    for (auto& e : g.entries) {
      std::vector<svrfmt::PachEntry> kids;
      const svrfmt::Bytes stage = svrfmt::Unpack(e.data);
      e.data = {};
      if (!svrfmt::IsPach(stage) || !svrfmt::PachRead(stage, kids)) continue;
      for (auto& k : kids) {
        const svrfmt::Bytes raw = svrfmt::Unpack(k.data);
        k.data = {};
        svrfmt::Model m;
        if (k.id == kPictures) s.pictures += raw.size();
        if (!svrfmt::IsJboy(raw) || !svrfmt::JboyRead(raw, m)) continue;
        s.models += raw.size();
        s.read = true;
        s.pieces += m.meshes.size();
        for (const auto& mesh : m.meshes) {
          s.points += mesh.verts.size();
          for (const auto& v : mesh.verts)
            if (const float d = std::hypot(v.pos[0], v.pos[1], v.pos[2]); d > s.reach && d < 1.0e6f) s.reach = d;
          for (const auto& strip : mesh.strips) {
            s.corners += strip.indices.size();
            if (strip.indices.size() > svrfmt::kMaxMeshCorners) s.longest = std::max<uint64_t>(s.longest, strip.indices.size());
          }
        }
      }
    }
  }
  return s;
}

std::string Count(uint64_t n) {
  std::string s = std::to_string(n);
  for (int at = int(s.size()) - 3; at > 0; at -= 3) s.insert(size_t(at), ",");
  return s;
}

}  // namespace

ArenaSize MeasureArena(const std::string& path) {
  std::error_code ec;
  const auto time = std::filesystem::last_write_time(path, ec);
  const uint64_t file = ec ? 0 : std::filesystem::file_size(path, ec);
  if (ec) return {};
  if (file < kSmallFile) {
    ArenaSize s;
    s.file = file;
    return s;
  }
  {
    std::unique_lock lock(g_mutex);
    g_done.wait(lock, [&] {
      const auto it = g_known.find(path);
      return it == g_known.end() || !it->second.busy;
    });
    Known& k = g_known[path];
    if (k.size.file == file && k.time == time) return k.size;
    k.busy = true, k.time = time;
  }
  const auto t0 = std::chrono::steady_clock::now();
  ArenaSize s = Measure(path);
  s.file = file;
  const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
  {
    std::lock_guard lock(g_mutex);
    Known& k = g_known[path];
    k.size = s, k.busy = false;
  }
  g_done.notify_all();
  REXLOG_INFO("[svr2011] arena room: {} has {} points, {} corners, {} pieces, {:.1f} MB (models {:.1f}, pictures {:.1f} MB unpacked; "
              "reaches {:.0f}; measured in {} ms)", path, s.points, s.corners, s.pieces, double(s.file) / 1048576.0, double(s.models) / 1048576.0,
              double(s.pictures) / 1048576.0, s.reach, ms);
  return s;
}

void MeasureArenasAhead(std::vector<std::string> paths) {
  if (paths.empty()) return;
  std::thread([paths = std::move(paths)] {
    rex::thread::set_current_thread_name("arena room");
    for (const auto& p : paths) MeasureArena(p);
  }).detach();
}

bool ArenaManyPieces(const std::string& path) { return MeasureArena(path).pieces > svrfmt::kMaxArenaMeshesNew; }

std::string ArenaTooBig(const std::string& path) {
  const ArenaSize s = MeasureArena(path);
  const Room& r = DeviceRoom();
  if (s.file > r.file)
    return Count(s.file >> 20) + " MB, this device takes up to " + Count(r.file >> 20) + " MB";
  if (!s.read) return "";
  // (no device's room: the game's own copy loop never ends on it, jboy.h - also with the test aid "off")
  if (s.longest) return "one piece of " + Count(s.longest) + " triangle corners, the game takes up to 65,535; save it again in the Mod Maker";
  if (s.points > r.points) return Count(s.points) + " points, this device takes up to " + Count(r.points);
  if (s.corners > r.corners) return Count(s.corners) + " triangle corners, this device takes up to " + Count(r.corners);
  if (const size_t memory = svrfmt::ArenaMemory(size_t(s.models), size_t(s.pictures)); memory > r.memory)
    return Count(memory >> 20) + " MB of models and pictures, there is room for " + Count(r.memory >> 20) + " MB";
  if (s.pieces > r.pieces) return Count(s.pieces) + " pieces, this device takes up to " + Count(r.pieces);
  return "";
}

}  // namespace svr2011
