// The Mod Maker on Android: the parts that have no Android side YET. Each stands in for a Windows-only file
// (named at its section) with the same functions, so every page links and says in plain words what it can't do
// here, instead of the page being left out. A section goes away when its real Android side is written:
//   the Blender link (blender_link.cpp: sockets), installing tools (launcher/setup_tab.c: they are in the app),
//   Report a problem (session_log.cpp).
#include <android/log.h>

#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <mutex>

#include "../app.h"
#include "../blender_link.h"
#include "../session_log.h"
#include "../tool_run.h"
#include "ask.h"
#include "shell.h"

extern "C" {
#include "../../launcher/move_warning.h"
#include "../../launcher/setup_tab.h"
}

namespace {
void CopyErr(wchar_t* err, size_t n, const char* text) {
  if (!err || !n) return;
  size_t i = 0;
  for (; text[i] && i + 1 < n; ++i) err[i] = wchar_t(uint8_t(text[i]));
  err[i] = 0;
}
}  // namespace

namespace mm {

// ---------------------------------------------------------------- session_log.cpp
// The session log is real: <game>/logs/modmaker_<time>.log (the app's own folder until a game folder is known),
// every Log line with its time. "Report a problem" is report_android.cpp.
namespace session {
namespace {
std::mutex g_mutex;
FILE* g_file = nullptr;
std::string g_pending;  // (lines from before the file could be opened)
std::string Stamp(const char* fmt) {
  const std::time_t t = std::time(nullptr);
  std::tm tm = {};
  localtime_r(&t, &tm);
  char b[64];
  std::strftime(b, sizeof b, fmt, &tm);
  return b;
}
void OpenLocked() {
  if (g_file) return;
  namespace fs = std::filesystem;
  // (where a player can reach it and send it: the game's logs folder - also before the pages know the game folder,
  // which is found a moment after the first line - else the app's own folder)
  std::string game = g_game.empty() ? android::GameFolder() : Utf8(g_game);
  if (!game.empty() && !android::StorageAllowed()) game.clear();
  const fs::path dir = (game.empty() ? fs::path(android::OwnFolder()) : fs::path(game)) / "logs";
  std::error_code ec;
  fs::create_directories(dir, ec);
  g_file = std::fopen((dir / ("modmaker_" + Stamp("%Y%m%d-%H%M%S") + ".log")).c_str(), "ab");
  if (g_file && !g_pending.empty()) std::fputs(g_pending.c_str(), g_file), g_pending.clear();
}
}  // namespace
void Line(const std::string& s) {
  __android_log_print(ANDROID_LOG_INFO, "ModMaker", "%s", s.c_str());  // (also where adb logcat reads it)
  std::lock_guard lock(g_mutex);
  const std::string line = Stamp("%H:%M:%S ") + s + "\n";
  OpenLocked();
  if (!g_file) {
    if (g_pending.size() < (1u << 20)) g_pending += line;
    return;
  }
  std::fputs(line.c_str(), g_file);
  std::fflush(g_file);
}
void InstallCrashHandler() {}
void PresentResult(long) {}
void Raw(const std::string& label, const std::string& text) { Line(label + "\n" + text); }
void Tick() {}
// (OpenReport, TestReport, TestReportSend: report_android.cpp)
}  // namespace session
}  // namespace mm

// ---------------------------------------------------------------- blender_link.cpp
namespace blender_link {
void On(const std::string&, Handler) {}
bool Send(const std::string&, const std::string&, std::function<void(bool, const mm::Json&)>) { return false; }
bool Listening() { return false; }
bool Paired() { return false; }
int Port() { return 0; }
std::string Code() { return {}; }
std::wstring NewJob(const std::string&) { return {}; }
std::string JobName(const std::wstring&) { return {}; }
std::wstring JobFile(const std::wstring&, const std::string&) { return {}; }
bool StartBlender(std::string& why, const std::wstring&) {
  why = "Blender does not run on Android: use the Blender link in the Mod Maker on a PC.";
  return false;
}
bool SendWhenPaired(const std::string&, const std::string&) { return false; }
std::string Quote(const std::string& s) {
  std::string q = "\"";
  for (char c : s) {
    if (c == '"' || c == '\\') q += '\\';
    q += c;
  }
  return q + "\"";
}
void Init() {}
void Shutdown() {}
void Tick() {}
void TopBarButton() {}
void SetOn(bool) {}
void SettingsSection() {}  // (no Blender on a phone: Settings shows no such section)
void InUse(std::function<std::wstring()>) {}
}  // namespace blender_link

// ---------------------------------------------------------------- launcher/move_warning.c (real: the same question)
extern "C" int move_warning_dir_has_moves(const WCHAR* dir) {
  namespace fs = std::filesystem;
  const fs::path d = mm_compat::Utf8(dir);
  std::error_code ec;
  if (fs::is_regular_file(d / "moves" / "pack.txt", ec)) return 1;
  FILE* f = std::fopen((d / "pack.txt").c_str(), "rb");
  if (!f) return 0;
  char line[512];
  int moves = 0;
  while (!moves && std::fgets(line, sizeof line, f)) {
    const char* c = line;
    while (*c == ' ' || *c == '\t') ++c;
    if (!*c || *c == '\r' || *c == '\n' || *c == '#') continue;
    if (!std::strstr(c, " SOBJ ")) moves = 1;
  }
  std::fclose(f);
  return moves;
}
extern "C" int move_warning_ask(HWND, const WCHAR* game, const WCHAR* mod_name, int headless) {
  namespace fs = std::filesystem;
  const fs::path off = fs::path(mm_compat::Utf8(game)) / "Mods" / ".no_move_warning";
  std::error_code ec;
  if (headless || fs::exists(off, ec)) return 1;
  const std::string name = mod_name && *mod_name ? mm_compat::Utf8(mod_name) : "the mod";
  bool dont = false;
  const int r = mm::android::Ask("Custom moves", "\"" + name + "\" has custom moves (ported or made by hand). Custom moves are experimental and "
                                 "most likely broken: they can land wrong, look odd or freeze a match. Install anyway?",
                                 {"Install", "Don't install"}, "Don't warn me again", &dont);
  if (r == 0 && dont)
    if (FILE* f = std::fopen(off.c_str(), "wb")) std::fclose(f);
  return r == 0;
}

// ---------------------------------------------------------------- launcher/setup_tab.c
// "Install what's missing" downloads Python and ffmpeg on Windows. On Android the tools are part of the app: there
// is nothing to download, and a missing one means the app's own unpacking failed (tools_setup.cpp says why).
extern "C" int setup_install(const WCHAR*, unsigned, setup_progress_fn, volatile LONG*, WCHAR* err, size_t errn) {
  CopyErr(err, errn, "On Android the tools are part of the app. Close the Mod Maker and open it again; if they are still missing, install the app again.");
  return 0;
}
extern "C" void setup_describe(unsigned, WCHAR* out, size_t n, unsigned long long* total) {
  CopyErr(out, n, "Nothing to download: the tools are part of the app.");
  if (total) *total = 0;
}
