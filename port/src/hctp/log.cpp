// HCTP rooms: the per-update log (test aid, SVR2011_TEST_HCTP_LOG). One line per wrestler per world update, in its
// own file - not the game log, no JSON: cheap enough to leave on for a whole run. It is what settles the open points
// of re_fighter_2011.md section 7 (and the guesses the act player rests on: see act.cpp).
//
// SVR2011_TEST_HCTP_LOG=1 -> hctp_updates.log in the game's working folder; =<path ending .log, or with a / or \>
// -> that file. The file is opened when an HCTP room's match starts and closed when it ends (a new match truncates
// it). Lines (fields "name=value", space separated; floats 2 decimals):
//   u     <match frame> i=<slot> room=<n> act=<act>.<x>.<y> t=<motion frame> prev=<previous act> pos=<x>,<y>,<z>
//         body=<x>,<y>,<z> yaw=<+276> att=<+455 hex> n=<+400>,<+404>,<+408> sup=<+457 hex> grd=<+520> nostage=<+556>
//         pass=<+496> nopush=<+564> col=<+476> down=<+1760> partner=<slot | -1 | hex> run=<+1286>/<+1287>
//         area=<+444> weapon=<+1828> [then the state reader's and the act player's own fields]
//   w     <match frame> slot=<weapon object 0-71> model=<+80> person=<+1156> pos=<+288, 4 decimals> rot=<+272> act=<+212>.<+216>
//         t=<+24> by=<the wrestler whose +1828 names it, -1 nobody>   only when something in it changed; "gone" when freed
//   class i=<slot> vt=<vtable>      once per wrestler (0x82002E30 = CChar, 0x8200FFF8 = the type-4 class)
//   sphere i=<slot> at=<sphere> r=<radius> flags=<hex>   each body sphere the stage collision tests, once
//   coll  <match frame> i=<slot> before=<pos> body=<body> after=<pos> body=<body>   around the collision manager
//         (sub_821E70C0), the first 120 updates of a match: who moves +288 and the body
//   note  <match frame> <text>      events (the act player's starts / ends / let-gos)
#include "hctp/hctp.h"
#include "sym/sym.h"

#include <filesystem>
#include <algorithm>

#include <cstdio>
#include <functional>

namespace svr2011::hctp {

namespace {

const char* const g_ulog_env = std::getenv("SVR2011_TEST_HCTP_LOG");
std::FILE* g_ulog = nullptr;
bool g_ulog_tried = false;
uint32_t g_ulog_frame = 0;
uint32_t g_coll_frames = 0;  // (collision-manager lines written this match)
uint32_t g_coll_more = 0;    // (more after a door switch: where the arrival goes - r3_door204)
uint32_t g_class_seen[8] = {};
std::vector<std::pair<uint32_t, uint32_t>> g_spheres_seen;  // (fighter, sphere)

std::string LogPath() {
  const std::string v = g_ulog_env ? g_ulog_env : "";
  const bool path = v.find('/') != std::string::npos || v.find('\\') != std::string::npos ||
                    (v.size() > 4 && v.compare(v.size() - 4, 4, ".log") == 0);
  return path ? v : (std::filesystem::current_path() / "hctp_updates.log").string();
}

int SlotOf(uint8_t* base, uint32_t f) {
  if (!f) return -1;
  for (int i = 0; i < 8; ++i)
    if (Rd32(base + kChars + 4 * uint32_t(i)) == f) return i;
  return -2;
}

std::string Partner(uint8_t* base, uint32_t p) {
  if (!p) return "-1";
  const int s = SlotOf(base, p);
  return s >= 0 ? std::to_string(s) : fmt::format("{:08X}", p);
}

std::string Pos(uint8_t* base, uint32_t at) {
  return fmt::format("{:.2f},{:.2f},{:.2f}", RdF(base + at), RdF(base + at + 4), RdF(base + at + 8));
}

// (a guest pointer that can be read: inside the 4 GB guest space, past the first page)
bool Guest(uint32_t p) { return p >= 0x10000u && p < 0xF0000000u; }

}  // namespace

bool UpdateLogOn() { return g_ulog != nullptr; }

void UpdateLogOpen() {
  if (!g_log || g_ulog || g_ulog_tried) return;
  g_ulog_tried = true;
  const std::string path = LogPath();
  // (the match before it - a rematch - keeps its own: hctp_updates.log -> hctp_updates_match1.log, ...)
  static int matches = 0;
  if (matches++ > 0) {
    const size_t dot = path.rfind('.');
    const std::string old = path.substr(0, dot) + fmt::format("_match{}", matches - 1) + (dot == std::string::npos ? "" : path.substr(dot));
    std::error_code failed;  // (a copy, not a rename: a test script holds the file open; the match goes on whatever comes of it)
    std::filesystem::copy_file(path, old, std::filesystem::copy_options::overwrite_existing, failed);
    REXLOG_INFO("hctp: the match before {} {}", failed ? "could not be kept in" : "is kept in", old);
  }
  g_ulog = std::fopen(path.c_str(), "w");
  REXLOG_INFO("hctp: per-update log {}: {}", path, g_ulog ? "open" : "could not be opened");
  if (g_ulog) std::fprintf(g_ulog, "# hctp per-update log (src/hctp/log.cpp has the fields)\n");
  std::fill(std::begin(g_class_seen), std::end(g_class_seen), 0u);
  g_spheres_seen.clear();
  g_coll_frames = 0, g_coll_more = 0;
}

void UpdateLogClose() {
  if (g_ulog) std::fclose(g_ulog);
  g_ulog = nullptr;
  g_ulog_tried = false;
}

void UpdateLogNote(const std::string& text) {
  if (g_ulog) std::fprintf(g_ulog, "note %u %s\n", g_ulog_frame, text.c_str());
}

// A line for each weapon in which something changed: "w <frame> slot= model= person= pos= rot= act=a.b t= by=<who holds it, -1 nobody>
// holder=<the man it names itself, -1 none> body=<its body's place> sup=<something under it>".
// (where a thrown one comes to lie: hctp-effects, 25 Dec)
void UpdateLogWeapons(uint8_t* base) {
  constexpr uint32_t kWeapons = 0x82DE0220;
  struct Seen {
    uint32_t w = 0, model = 0, act = 0, variant = 0;
    float place[6] = {}, body[3] = {};
    uint32_t holder = 0;
    int by = -1;
    bool operator==(const Seen&) const = default;
  };
  static Seen last[72];
  static std::FILE* log = nullptr;
  static uint32_t frame = 0;
  if (log != g_ulog || g_ulog_frame < frame) std::fill(std::begin(last), std::end(last), Seen{});  // (a new match: every weapon again)
  log = g_ulog, frame = g_ulog_frame;
  int by[72];
  std::fill(std::begin(by), std::end(by), -1);
  for (int i = 0; i < 8; ++i)
    if (const uint32_t f = Rd32(base + kChars + 4 * uint32_t(i)))
      if (const uint32_t held = Rd32(base + f + 1828); held < 72) by[held] = i;
  for (uint32_t k = 0; k < 72; ++k) {
    Seen now;
    now.w = Rd32(base + kWeapons + 4 * k), now.by = by[k];
    if (now.w) {
      now.model = Rd32(base + now.w + 80), now.act = Rd32(base + now.w + 212), now.variant = Rd32(base + now.w + 216);
      now.holder = Rd32(base + now.w + 96);
      if (const uint32_t b = Rd32(base + now.w + 304); Guest(b))
        for (uint32_t n = 0; n < 3; ++n) now.body[n] = RdF(base + b + 4 * n);
      for (uint32_t n = 0; n < 3; ++n) now.place[n] = RdF(base + now.w + 288 + 4 * n), now.place[3 + n] = RdF(base + now.w + 272 + 4 * n);
    }
    if (now == last[k]) continue;
    last[k] = now;
    if (!now.w) {
      std::fprintf(g_ulog, "w %u slot=%u gone\n", g_ulog_frame, k);
      continue;
    }
    const float* p = now.place;
    std::fprintf(g_ulog, "w %u slot=%u model=%u person=%u pos=%.4f,%.4f,%.4f rot=%.4f,%.4f,%.4f act=%u.%u t=%.2f by=%d holder=%d body=%.2f,%.2f,%.2f sup=%u\n", g_ulog_frame, k, now.model,
                 Rd32(base + now.w + 1156), p[0], p[1], p[2], p[3], p[4], p[5], now.act, now.variant, RdF(base + now.w + 24), now.by,
                 SlotOf(base, now.holder), now.body[0], now.body[1], now.body[2], uint32_t(base[now.w + 457]));
  }
}

void UpdateLogFighters(uint8_t* base, uint32_t frame, const std::function<std::string(int, uint32_t)>& extra) {
  if (!g_ulog) return;
  g_ulog_frame = frame;
  UpdateLogWeapons(base);
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = Rd32(base + kChars + 4 * uint32_t(i));
    if (!f) continue;
    if (g_class_seen[i] != f) {
      g_class_seen[i] = f;
      std::fprintf(g_ulog, "class i=%d f=%08X vt=%08X\n", i, f, Rd32(base + f));
    }
    const uint32_t body = Rd32(base + f + 304);
    const std::string line = fmt::format(
        "u {} i={} room={} act={}.{}.{} t={:.2f} prev={} pos={} body={} yaw={:.2f} att={:02X} n={} sup={:02X} grd={} "
        "nostage={} pass={} nopush={} col={} down={:.2f} partner={} run={}/{} area={} weapon={}{}",
        frame, i, HctpRoom(), Rd32(base + f + 212) & 0x7FFF, Rd32(base + f + 216), Rd32(base + f + 220),
        RdF(base + f + 24), Rd32(base + f + 228), Pos(base, f + 288), Guest(body) ? Pos(base, body) : std::string("-"),
        RdF(base + f + 276), base[f + 455], Pos(base, f + 400), base[f + 457], Rd32(base + f + 520),
        Rd32(base + f + 556), Rd32(base + f + 496), Rd32(base + f + 564), Rd32(base + f + 476), RdF(base + f + 1760),
        Partner(base, Rd32(base + f + 96)), base[f + 1286], base[f + 1287], base[f + 444],
        int32_t(Rd32(base + f + 1828)), extra ? extra(i, f) : std::string());
    std::fprintf(g_ulog, "%s\n", line.c_str());
  }
  if (frame % 60 == 0) std::fflush(g_ulog);
}

// From the stage-collision hook (sub_821E5910(component, sphere, out)): each body sphere once.
void UpdateLogSphere(uint8_t* base, uint32_t f, uint32_t sphere) {
  if (!g_ulog || !Guest(sphere) || g_spheres_seen.size() > 256) return;
  for (const auto& s : g_spheres_seen)
    if (s.first == f && s.second == sphere) return;
  g_spheres_seen.push_back({f, sphere});
  std::fprintf(g_ulog, "sphere i=%d at=%08X r=%.2f flags=%08X\n", SlotOf(base, f), sphere, RdF(base + sphere + 32),
               Rd32(base + sphere + 36));
}

void UpdateLogCollAfterDoor() { g_coll_more = 40; }

}  // namespace svr2011::hctp

// The collision manager, once a frame (sub_821E70C0(manager): +48 the count, +52 the components): the first 120
// updates of an HCTP room's match with the log on, each wrestler's +288 and body before and after it.
REX_EXTERN(__imp__sub_821E70C0);
REX_HOOK_RAW(sub_821E70C0) {
  using namespace svr2011::hctp;
  if (!UpdateLogOn() || (g_coll_frames >= 120 && g_coll_more == 0) || !HctpRoomActive()) {
    __imp__sub_821E70C0(ctx, base);
    if (HctpRoomActive() && Cur().game) svr2011::sym::HoldAboard(base);
    return;
  }
  if (g_coll_frames >= 120) --g_coll_more;
  ++g_coll_frames;
  std::string before[8];
  for (int i = 0; i < 8; ++i)
    if (const uint32_t f = Rd32(base + kChars + 4 * uint32_t(i))) {
      const uint32_t body = Rd32(base + f + 304);
      before[i] = Pos(base, f + 288) + " body=" + (Guest(body) ? Pos(base, body) : std::string("-"));
    }
  __imp__sub_821E70C0(ctx, base);
  if (Cur().game) svr2011::sym::HoldAboard(base);
  for (int i = 0; i < 8; ++i)
    if (const uint32_t f = Rd32(base + kChars + 4 * uint32_t(i)); f && !before[i].empty()) {
      const uint32_t body = Rd32(base + f + 304);
      // (b704 / b768: the body's other two position copies, after - added 17 Dec at the end of the line)
      std::fprintf(g_ulog, "coll %u i=%d before=%s after=%s body=%s b704=%s b768=%s\n", Rd32(base + kMatchFrames), i,
                   before[i].c_str(), Pos(base, f + 288).c_str(), Guest(body) ? Pos(base, body).c_str() : "-",
                   Guest(body) ? Pos(base, body + 704).c_str() : "-", Guest(body) ? Pos(base, body + 768).c_str() : "-");
    }
}
