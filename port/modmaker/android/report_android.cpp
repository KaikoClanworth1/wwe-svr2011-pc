// The Mod Maker on Android: "Report a problem" (session_log.h's OpenReport).
//
// On Windows the Mod Maker sends its report itself (session_log.cpp + launcher/report_send.c: WinHTTP, the saved
// online sign-in). On a phone the GAME sends it: this app never reads the sign-in. The form here asks what the
// Windows form asks, makes the same report zip with the same clean-up, writes one report at a time into
//     <game>/Reports/modmaker/   report.json   the answers (report_send.c's report_json keys, no "contact")
//                                report.zip    logs, project state, tools check, the mods' small text files
//                                image0..4.*   the pictures the player picked
// and starts the game's entry activity with the action below and NOTHING else: the intent only says "there is one";
// the game looks in that folder by its own path (agreed with the Android chat, 30 Dec 2026), shows it at its own
// Report a problem, and the player presses Send there. After a good send the game deletes those files. No game, or one too old to know the action: the form says
// so and where the report lies.
//
// The gathering below (the logs, the project, the converters' last report, the mod doctor, the game's logs and
// mods' text files) and Redact are session_log.cpp's, repeated here because that file is the Windows one (crash
// handler, WinHTTP, the clipboard). A change there to what a report holds belongs here too.
#include <GLES3/gl3.h>
#include <jni.h>
#include <sys/system_properties.h>
#include <sys/sysinfo.h>
#include <unistd.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_system.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <functional>
#include <string>
#include <thread>
#include <vector>

#include "imgui.h"

#include "../app.h"
#include "../mod_check.h"
#include "../session_log.h"
#include "../tool_run.h"
#include "ask.h"
#include "shell.h"
extern "C" {
#include "../../launcher/report_urls.h"
#include "../../launcher/report_english.h"
}

#ifndef PORT_VERSION
#define PORT_VERSION "dev"
#endif

namespace mm::session {

namespace {

constexpr char kGamePackage[] = "io.github.kaikoclanworth1.svr2011";
constexpr char kAction[] = "io.github.kaikoclanworth1.svr2011.action.REPORT_FROM_MODMAKER";
constexpr char kGameActivity[] = "io.github.kaikoclanworth1.svr2011.InstallActivity";  // (the game's exported entry)
constexpr size_t kReportLogs = 5;       // this session's log and the 4 before
constexpr size_t kTextCap = 8u << 20;   // a log in a report: its last 8 MB
constexpr size_t kSmallCap = 2u << 20;  // anything else: its last 2 MB
constexpr int kMaxPictures = 5;

// (the Windows form's own lists and words)
const char* const kKinds[] = {"The Mod Maker crashed (closed by itself)", "The Mod Maker froze or hung",
                              "A converter or a port failed", "A mod I made doesn't work in the game",
                              "Something looks or sounds wrong", "Installing or testing in the game",
                              "Something else"};
const char* const kAgain[] = {"Every time", "Sometimes", "It happened once"};

std::string Stamp(const char* format) {
  const std::time_t t = std::time(nullptr);
  std::tm tm = {};
  localtime_r(&t, &tm);
  char b[64];
  std::strftime(b, sizeof b, format, &tm);
  return b;
}

std::string Prop(const char* name) {
  char v[PROP_VALUE_MAX] = "";
  __system_property_get(name, v);
  return v;
}

// The Mod Maker's logs in a folder, newest first (names are modmaker_<date>-<time>: by name = by age).
std::vector<fs::path> Logs(const fs::path& dir) {
  std::vector<fs::path> out;
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(dir, ec)) {
    const std::string n = e.path().filename().string();
    if (e.is_regular_file(ec) && n.rfind("modmaker_", 0) == 0 && e.path().extension() == ".log") out.push_back(e.path());
  }
  std::sort(out.begin(), out.end(), [](const fs::path& a, const fs::path& b) { return a.filename() > b.filename(); });
  return out;
}

// A text file's last `cap` bytes; "" if it can't be read.
std::string ReadTail(const fs::path& file, size_t cap) {
  FILE* f = std::fopen(file.c_str(), "rb");
  if (!f) return "";
  fseeko(f, 0, SEEK_END);
  const long long n = ftello(f);
  const long long c = static_cast<long long>(cap), from = n > c ? n - c : 0;
  fseeko(f, from, SEEK_SET);
  std::string s(size_t(n - from), '\0');
  s.resize(std::fread(s.data(), 1, s.size(), f));
  std::fclose(f);
  if (from) s = "(... the first " + Human(size_t(from)) + " left out)\n" + s;
  return s;
}

bool IsText(const fs::path& p) {
  const std::string x = Lower(p.extension().string());
  return x == ".txt" || x == ".json" || x == ".log" || x == ".ini" || x == ".toml" || x == ".csv";
}

// The newest file under `dir` whose name matches (recursive).
fs::path Newest(const fs::path& dir, const std::function<bool(const fs::path&)>& match) {
  fs::path best;
  fs::file_time_type when{};
  std::error_code ec;
  for (fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end; it != end; it.increment(ec)) {
    if (ec) break;
    if (!it->is_regular_file(ec) || !match(it->path())) continue;
    const auto t = it->last_write_time(ec);
    if (best.empty() || t > when) best = it->path(), when = t;
  }
  return best;
}

// Internet addresses (x.x.x.x; loopback kept, lines with "ersion" kept: version numbers) and secrets (a value given
// to a password / token / key: "password=..." keeps "password=") - session_log.cpp's Redact without the Windows
// user folder (a phone's paths name no person).
std::string Redact(const std::string& text) {
  std::string out;
  out.reserve(text.size());
  size_t i = 0;
  while (i <= text.size()) {
    size_t e = text.find('\n', i);
    if (e == std::string::npos) e = text.size();
    std::string line = text.substr(i, e - i);
    const std::string low = Lower(line);
    for (const char* secret : {"password", "passwd", "token", "secret", "api_key", "apikey"})
      if (const size_t at = low.find(secret); at != std::string::npos) {
        size_t p = at + std::strlen(secret);
        while (p < line.size() && p < at + std::strlen(secret) + 4 && (line[p] == ' ' || line[p] == '"' || line[p] == '\'')) ++p;
        if (p < line.size() && (line[p] == '=' || line[p] == ':')) {
          line = line.substr(0, p + 1) + " (removed)";
          break;
        }
      }
    if (low.find("ersion") == std::string::npos) {
      std::string r;
      for (size_t k = 0; k < line.size();) {
        auto digit = [&](size_t p) { return p < line.size() && line[p] >= '0' && line[p] <= '9'; };
        if (digit(k) && (k == 0 || (!digit(k - 1) && line[k - 1] != '.'))) {
          size_t p = k;
          int parts = 0, first = -1;
          bool ok = true;
          for (; parts < 4 && ok; ++parts) {
            const size_t s = p;
            int v = 0;
            while (digit(p) && p - s < 3) v = v * 10 + (line[p++] - '0');
            if (p == s || v > 255) ok = false;
            if (parts == 0) first = v;
            if (ok && parts < 3) {
              if (p < line.size() && line[p] == '.') ++p;
              else ok = false;
            }
          }
          if (ok && !digit(p) && !(p + 1 < line.size() && line[p] == '.' && digit(p + 1))) {
            r += first == 127 ? line.substr(k, p - k) : "x.x.x.x";
            k = p;
            continue;
          }
        }
        r += line[k++];
      }
      line = r;
    }
    out += line;
    if (e < text.size()) out += '\n';
    i = e + 1;
  }
  return out;
}

// The version, the phone and the settings: report.txt's head.
std::string SystemText(const std::string& gpu) {
  std::string t = "Mod Maker " PORT_VERSION " for Android\n";
  t += "Android " + Prop("ro.build.version.release") + " (API " + Prop("ro.build.version.sdk") + "), " + Prop("ro.product.manufacturer") + " " +
       Prop("ro.product.model") + ", chip " + Prop("ro.board.platform") + "\n";
  struct sysinfo si = {};
  sysinfo(&si);
  t += "CPU threads " + std::to_string(sysconf(_SC_NPROCESSORS_ONLN)) + ", memory " + Human(size_t(si.totalram) * si.mem_unit) + " (" +
       Human(size_t(si.freeram) * si.mem_unit) + " free), GPU " + (gpu.empty() ? std::string("?") : gpu) + "\n";
  char scale[32];
  std::snprintf(scale, sizeof scale, "%.2f", g_scale);
  t += "game folder " + (g_game.empty() ? std::string("(none)") : Utf8(g_game)) + "\n";
  t += "settings: text size " + std::to_string(g_settings.font) + " px, UI scale " + scale + ", log " + (g_settings.log_open ? "open" : "closed") + "\n";
  for (const auto& d : g_settings.my_discs)
    t += "my game discs: " + d.key + " (" + d.id + ") " + Utf8(d.path) + (d.dlc.empty() ? "" : ", DLC " + Utf8(d.dlc)) + "\n";
  if (g_settings.my_discs.empty()) t += "my game discs: (none set)\n";
  for (const auto& r : g_settings.recent) t += "settings: recent project " + Utf8(r) + "\n";
  return t;
}

const char* const kModKinds[] = {"Superstars", "Attires", "Arenas", "Moves", "Backstage", "Signs", "Media", "Backgrounds", "MatchTypes", "Cutscenes", "Weapons"};

std::string ModDoctor(const fs::path& game) {
  if (game.empty()) return "(no game folder)\n";
  std::string text;
  auto put = [&](const std::string& who, const std::vector<Problem>& p) {
    if (p.empty()) text += who + " | ok\n";
    for (const auto& x : p) text += who + (x.error ? " | MUST FIX | " : " | check | ") + x.text + (x.fix.empty() ? "" : " | " + x.fix) + "\n";
  };
  put("(set)", CheckInstalledSet());
  std::error_code ec;
  for (const char* kind : kModKinds)
    for (const auto& e : fs::directory_iterator(game / "Mods" / kind, ec))
      if (e.is_directory(ec) && e.path().filename().string()[0] != '.') put(std::string(kind) + "/" + e.path().filename().string(), CheckModFolder(kind, e.path()));
  return text;
}

// The game's side of a problem: its newest logs and crash notes, every installed mod's small text files, the Music
// folder's file names (session_log.cpp's GameFiles).
void GameFiles(const fs::path& game, const std::function<void(std::string, const std::string&)>& add) {
  std::error_code ec;
  auto newest = [&](const fs::path& dir, const std::string& prefix, const std::string& ext, size_t n) {
    std::vector<std::pair<fs::file_time_type, fs::path>> v;
    for (const auto& e : fs::directory_iterator(dir, ec)) {
      const std::string f = e.path().filename().string();
      if (e.is_regular_file(ec) && f.rfind(prefix, 0) == 0 && Lower(e.path().extension().string()) == ext) v.push_back({e.last_write_time(ec), e.path()});
    }
    std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    if (v.size() > n) v.resize(n);
    return v;
  };
  for (const auto& [t, p] : newest(game / "logs", "svr2011", ".log", 3)) add("game/logs/" + p.filename().string(), ReadTail(p, kTextCap));
  for (const auto& [t, p] : newest(game / "logs", "matchbox_", ".txt", 3)) add("game/logs/" + p.filename().string(), ReadTail(p, kSmallCap));
  for (const auto& [t, p] : newest(game / "UserData" / "crashes", "crash_", ".txt", 3)) add("game/crashes/" + p.filename().string(), ReadTail(p, kSmallCap));
  for (const char* kind : kModKinds)
    for (const auto& e : fs::directory_iterator(game / "Mods" / kind, ec)) {
      if (!e.is_directory(ec) || e.path().filename().string()[0] == '.') continue;
      const std::string at = std::string("game/mods/") + kind + "/" + e.path().filename().string() + "/";
      Bytes man;
      std::string moves = "moves.txt";
      if (svrfmt::ReadFile(PathStr(e.path() / "manifest.txt"), man)) {
        const std::string t(man.begin(), man.end());
        add(at + "manifest.txt", t);
        if (const std::string m = Value(t, "moves"); !m.empty()) moves = m;
      }
      for (const fs::path f : {fs::path(moves), fs::path("moves") / "pack.txt", fs::path("pack.txt"), fs::path(".applied")})
        if (fs::is_regular_file(e.path() / f, ec) && fs::file_size(e.path() / f, ec) <= kSmallCap) add(at + f.generic_string(), ReadTail(e.path() / f, kSmallCap));
    }
  std::string music;
  for (const auto& e : fs::recursive_directory_iterator(game / "Music", ec))
    if (e.is_regular_file(ec)) music += fs::relative(e.path(), game / "Music", ec).generic_string() + "  " + std::to_string(e.file_size(ec)) + "\n";
  add("game/music.txt", music.empty() ? std::string("(no Music folder, or empty)\n") : music);
  if (fs::is_regular_file(game / "Music" / ".mod_themes", ec)) add("game/music_mod_themes.txt", ReadTail(game / "Music" / ".mod_themes", kSmallCap));
}

// What the report needs from the UI thread, taken before the worker starts.
struct Snapshot {
  std::string description, system, project, tools, problem, happens, what, before;
  fs::path game, project_file;
  std::vector<std::string> pictures;
};

std::string JsonText(const std::string& s) {
  std::string o = "\"";
  for (const unsigned char c : s) {
    if (c == '"' || c == '\\') o += '\\', o += char(c);
    else if (c == '\n') o += "\\n";
    else if (c == '\r') o += "\\r";
    else if (c == '\t') o += "\\t";
    else if (c < 0x20) {
      char b[8];
      std::snprintf(b, sizeof b, "\\u%04x", c);
      o += b;
    } else
      o += char(c);
  }
  return o + "\"";
}

// The hint for the server's duplicate check: the newest session log's last error line (as session_log.cpp).
std::string Signature(const fs::path& log_dir) {
  for (const auto& p : Logs(log_dir)) {
    const std::string text = ReadTail(p, 1u << 20);
    size_t at = text.rfind("error");
    if (at == std::string::npos) at = text.rfind("failed");
    if (at == std::string::npos) return {};
    const size_t b = text.rfind('\n', at), e = text.find('\n', at);
    const size_t from = b == std::string::npos ? 0 : b + 1;
    return Redact(text.substr(from, (e == std::string::npos ? text.size() : e) - from));
  }
  return {};
}

// Makes the report in <game>/Reports/modmaker (a worker thread). "" = done, else what went wrong.
std::string BuildReport(const Snapshot& s, fs::path& dir_out) {
  std::vector<ZipEntry> z;
  auto add = [&](std::string name, const std::string& text) {
    std::replace(name.begin(), name.end(), '\\', '/');
    const std::string r = Redact(text);
    z.push_back({name, Bytes(r.begin(), r.end())});
  };
  add("report.txt", s.description + "\n\nSvR 2011 Mod Maker (Android) problem report, made " + Stamp("%Y-%m-%d %H:%M:%S") + "\n" + s.system +
                        "contents: the newest Mod Maker session logs (logs/), the open project's text files (project/), the "
                        "converters' newest report and log (convert/), the tools check (tools.txt), the mod doctor on the "
                        "installed mods (mod_doctor.txt), the game's newest logs (game/logs/) and crash notes (game/crashes/), "
                        "every installed mod's manifest, moves list and pack list (game/mods/), the Music folder's file names "
                        "(game/music.txt); internet addresses and values given to passwords, tokens and keys blanked\n");
  const fs::path own_logs = fs::path(android::OwnFolder()) / "logs";
  const fs::path log_dir = s.game.empty() ? own_logs : s.game / "logs";
  std::vector<fs::path> logs = Logs(log_dir);
  if (log_dir != own_logs)  // (a session before the game folder could be read)
    for (const auto& p : Logs(own_logs)) logs.push_back(p);
  for (size_t i = 0; i < logs.size() && i < kReportLogs; ++i) add("logs/" + logs[i].filename().string(), ReadTail(logs[i], kTextCap));
  add("project/state.txt", s.project);
  if (!s.project_file.empty()) {
    std::error_code ec;
    if (fs::is_directory(s.project_file, ec)) {
      for (const auto& e : fs::recursive_directory_iterator(s.project_file, ec))
        if (e.is_regular_file(ec) && IsText(e.path()) && e.file_size(ec) <= kSmallCap)
          add("project/" + fs::relative(e.path(), s.project_file, ec).generic_string(), ReadTail(e.path(), kSmallCap));
    } else {
      Bytes d;
      std::vector<ZipEntry> inside;
      if (fs::file_size(s.project_file, ec) <= (512u << 20) && svrfmt::ReadFile(PathStr(s.project_file), d) && svrfmt::ZipRead(d, inside))
        for (const auto& e : inside)
          if (IsText(fs::path(e.name)) && e.data.size() <= kSmallCap) add("project/" + e.name, std::string(e.data.begin(), e.data.end()));
    }
  }
  if (!s.game.empty()) {
    const fs::path work = s.game / "Mods" / ".convert";
    const fs::path rep = Newest(work, [](const fs::path& p) { return Lower(p.filename().string()) == "report.json"; });
    const fs::path log = Newest(work, [](const fs::path& p) { return Lower(p.extension().string()) == ".log"; });
    std::error_code ec;
    if (!rep.empty()) add("convert/" + fs::relative(rep, work, ec).generic_string(), ReadTail(rep, kSmallCap));
    if (!log.empty()) add("convert/" + fs::relative(log, work, ec).generic_string(), ReadTail(log, kSmallCap));
    if (rep.empty() && log.empty()) add("convert/none.txt", "No report.json or log in Mods/.convert.\n");
  }
  add("tools.txt", s.tools);
  add("mod_doctor.txt", ModDoctor(s.game));
  if (!s.game.empty()) GameFiles(s.game, add);

  // one report at a time: the folder is emptied first
  const fs::path dir = (s.game.empty() ? fs::path(android::OwnFolder()) : s.game) / "Reports" / "modmaker";
  dir_out = dir;
  std::error_code ec;
  fs::remove_all(dir, ec);
  fs::create_directories(dir, ec);
  // (the server takes a report zip of 25 MB at most - reports.py MAX_ZIP - and the game checks it: while the zip is
  // over 24 MB the largest text in it keeps only its newer half)
  Bytes packed = ZipWrite(z);
  for (int pass = 0; pass < 12 && packed.size() > (24u << 20); ++pass) {
    auto big = std::max_element(z.begin(), z.end(), [](const ZipEntry& a, const ZipEntry& b) { return a.data.size() < b.data.size(); });
    if (big == z.end() || big->data.size() < 4096) break;
    const size_t cut = big->data.size() / 2;
    const std::string note = "(... the first " + Human(cut) + " left out: the report was too large)\n";
    Bytes half(note.begin(), note.end());
    half.insert(half.end(), big->data.begin() + long(cut), big->data.end());
    big->data = std::move(half);
    packed = ZipWrite(z);
  }
  if (!svrfmt::WriteFile(PathStr(dir / "report.zip"), packed)) return "The report could not be written to " + PathStr(dir) + ".";
  int n = 0;
  for (const auto& p : s.pictures) {
    if (n >= kMaxPictures) break;
    std::string ext = Lower(fs::path(p).extension().string());
    if (ext == ".jpeg") ext = ".jpg";
    if (ext != ".png" && ext != ".jpg" && ext != ".webp") continue;
    const std::string name = "image" + std::to_string(n) + ext;
    fs::copy_file(p, dir / name, fs::copy_options::overwrite_existing, ec);
    if (ec) continue;
    ++n;
  }
  const std::string json = "{\"format\":1,\"app\":\"modmaker\",\"version\":" + JsonText(PORT_VERSION) + ",\"platform\":\"android\",\"os\":" +
                           JsonText("Android " + Prop("ro.build.version.release") + ", " + Prop("ro.product.model")) + ",\"problem\":" + JsonText(s.problem) + ",\"happens\":" + JsonText(s.happens) +
                           ",\"what\":" + JsonText(s.what) + ",\"before\":" + JsonText(s.before) + ",\"signature\":" + JsonText(Signature(log_dir)) +
                           "}\n";  // (exactly the game's ReportSend.Answers keys; contact and the sign-in are the game's)
  if (!svrfmt::WriteFile(PathStr(dir / "report.json"), Bytes(json.begin(), json.end()))) return "The report could not be written to " + PathStr(dir) + ".";
  Line("report: " + PathStr(dir) + " (" + std::to_string(z.size()) + " files in the zip, " + std::to_string(n) + " picture(s))");
  return {};
}

std::string g_test_game;  // TestReportGame: another package stands in for the game at the hand-over
// 1 the game took it, 0 the game is there but does not know the action (too old), -1 no game.
int StartGameReport() {
  JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
  jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
  if (!env || !activity) return -1;
  int r = -1;
  jclass cls = env->GetObjectClass(activity);
  if (jmethodID id = env->GetMethodID(cls, "startGameReport", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)I")) {
    jstring a = env->NewStringUTF(g_test_game.empty() ? kGamePackage : g_test_game.c_str()), b = env->NewStringUTF(kAction), c = env->NewStringUTF(kGameActivity);
    r = env->CallIntMethod(activity, id, a, b, c);
    env->DeleteLocalRef(a), env->DeleteLocalRef(b), env->DeleteLocalRef(c);
  }
  if (env->ExceptionCheck()) env->ExceptionClear(), r = -1;
  env->DeleteLocalRef(cls);
  env->DeleteLocalRef(activity);
  return r;
}

std::string g_test_what;  // TestReport: the form answered by a test, nothing started

}  // namespace

// The form (a dialog over the page), the gathering, the hand-over.
void OpenReport(std::function<std::string()> project_state) {
  static int kind = 0, again = 0;
  static char what[4096] = "", before[2048] = "";
  static std::vector<std::string> pictures;
  std::string why, done_text;
  std::atomic<int> stage{0};  // 0 the form, 1 gathering, 2 done (done_text says how it went)
  std::string error;
  fs::path dir;
  const bool test = !g_test_what.empty();
  if (test) std::snprintf(what, sizeof what, "%s", g_test_what.c_str());
  Line("report: the report window opened");
  auto start = [&] {
    Snapshot s;
    s.problem = kKinds[kind], s.happens = kAgain[again], s.what = what, s.before = before;
    s.description = "Problem: " + s.problem + "\nHow often: " + s.happens + "\n\nWhat happened:\n" + s.what + (s.before.empty() ? "" : "\n\nJust before:\n" + s.before);
    const char* gpu = reinterpret_cast<const char*>(glGetString(GL_RENDERER));  // (the UI thread: its GL context)
    s.system = SystemText(gpu ? gpu : "");
    s.game = g_game.empty() ? fs::path() : fs::path(Utf8(g_game));
    s.project_file = g_project_file.empty() ? fs::path() : fs::path(Utf8(g_project_file));
    s.project = "page " + std::string(PageName(g_project_page)) + "\nfile " + (g_project_file.empty() ? std::string("(unsaved)") : Utf8(g_project_file)) + "\n\n" +
                (project_state ? project_state() : "");
    s.tools = ToolsReport();
    s.pictures = pictures;
    if (!g_game.empty()) MoveInfos(), EntrancesReady();  // (the game data the mod doctor shares with the pages: loaded here first)
    Line("report: making a report");
    stage = 1;
    // (the worker only gathers and says it is through; the dialog's own frame takes it from there. Not through
    // OnUiThread: what is posted to the UI thread waits while a dialog is open, and this dialog waited for it -
    // seen on the A51, 30 Dec 2026: "Gathering the report ..." for good.)
    std::thread([&, s] {
      fs::path d;
      const std::string e = BuildReport(s, d);
      error = e, dir = d;
      stage = 2;  // (atomic: written last)
    }).detach();
  };
  bool handed = false;
  auto finish = [&] {  // the dialog's frame, once, when the worker is through
    handed = true;
    if (!error.empty()) {
      done_text = error;
    } else if (test) {
      done_text = "test: the report is in " + PathStr(dir) + " (the game was not started).";
    } else {
      const int r = StartGameReport();
      Line("report: handed to the game: " + std::to_string(r));
      done_text = r == 1   ? "The game's launcher is opening with your report: check it there and press Send."
                  : r == 0 ? "This game is too old to take a report from the Mod Maker: update the game, then press Report a problem here again. "
                             "Your report is kept in " + PathStr(dir) + "."
                           : "The game isn't installed on this phone, so the report can't be sent from here. It is kept in " + PathStr(dir) + ".";
    }
    Line("report: " + done_text);
  };
  if (test) start();
  android::RunModal([&] {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float ui = android::UiScaleUsed();
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x / 2, vp->Pos.y + 8 * ui), ImGuiCond_Always, ImVec2(0.5f, 0));
    ImGui::SetNextWindowSize(ImVec2(std::min(vp->Size.x * 0.96f, 900 * ui), vp->Size.y - 16 * ui));
    ImGui::Begin("Report a problem##mm_report", nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
    bool open = true;
    if (stage == 1) {
      const char spin[] = "|/-\\";
      ImGui::Text("%c  Gathering the report ...", spin[int(ImGui::GetTime() * 8) & 3]);
      ImGui::PushTextWrapPos(0);
      ImGui::TextDisabled("The logs, your project, the converters' last report, the tools and the mod doctor on every installed mod: with many mods this takes a moment.");
      ImGui::PopTextWrapPos();
    } else if (stage == 2) {
      if (!handed) finish();
      ImGui::PushTextWrapPos(0);
      ImGui::TextUnformatted(done_text.c_str());
      ImGui::PopTextWrapPos();
      ImGui::Spacing();
      if (ImGui::Button("Close", ImVec2(140 * ui, 0)) || test) open = false;
    } else {
      ImGui::PushTextWrapPos(0);
      ImGui::TextWrapped("Tell us what went wrong. The report also has the Mod Maker's own record of what it did. It is handed to the game, which "
                         "shows it to you and sends it from your account when you press Send there.");
      ImGui::PopTextWrapPos();
      ImGui::SetNextItemWidth(-1);
      ImGui::Combo("##kind", &kind, kKinds, IM_ARRAYSIZE(kKinds));
      ImGui::SetNextItemWidth(-1);
      ImGui::Combo("##again", &again, kAgain, IM_ARRAYSIZE(kAgain));
      ImGui::TextUnformatted("What happened?");
      ImGui::InputTextMultiline("##what", what, sizeof what, ImVec2(-1, 96 * ui));
      ImGui::TextUnformatted("What were you doing just before? (optional)");
      ImGui::InputTextMultiline("##before", before, sizeof before, ImVec2(-1, 60 * ui));
      ImGui::TextUnformatted("Pictures (up to 5): screenshots of the problem help a lot.");
      for (size_t i = 0; i < pictures.size(); ++i) {
        ImGui::PushID(int(i));
        if (ImGui::SmallButton("Remove")) {
          pictures.erase(pictures.begin() + long(i));
          ImGui::PopID();
          break;
        }
        ImGui::SameLine();
        ImGui::TextUnformatted(fs::path(pictures[i]).filename().string().c_str());
        ImGui::PopID();
      }
      ImGui::BeginDisabled(pictures.size() >= size_t(kMaxPictures));
      if (ImGui::Button("Add pictures...")) {
        static const COMDLG_FILTERSPEC spec[] = {{L"Pictures (*.png, *.jpg, *.webp)", L"*.png;*.jpg;*.jpeg;*.webp"}};
        for (const auto& f : PickFiles(L"Pictures for the report", spec, 1))
          if (pictures.size() < size_t(kMaxPictures)) pictures.push_back(Utf8(f));
      }
      ImGui::EndDisabled();
      if (!why.empty()) ImGui::TextColored(ImVec4(0.9f, 0.4f, 0.3f, 1), "%s", why.c_str());
      ImGui::Spacing();
      if (ImGui::Button("Make the report and open the game", ImVec2(360 * ui, 0))) {
        // (the same words the Windows form and the server refuse or ask about)
        why.clear();
        if (!what[0]) why = "Say what happened first.";
        else if (report_text_has_url(what) || report_text_has_url(before)) why = REPORT_NO_URLS;
        else if (!report_text_is_english(what) || !report_text_is_english(before)) why = REPORT_NOT_ENGLISH;
        if (why.empty()) start();
      }
      ImGui::SameLine();
      if (ImGui::Button("Cancel", ImVec2(120 * ui, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) open = false;
    }
    ImGui::End();
    return open || stage == 1;
  });
  if (stage == 2 && error.empty()) what[0] = before[0] = 0, pictures.clear();  // (handed over: the form starts empty next time)
  Line("report: the report window closed");
}

// Test aids: the report made from a test's own words into the report folder, the game not started.
void TestReport(const std::string& what) {
  g_test_what = what.empty() ? "test report" : what;
  OpenReport({});
  g_test_what.clear();
}
void TestReportSend(const std::string&) {}
// Test aid for the two refusals, seen without touching the game on the phone: a package that is not installed
// ("the game isn't installed") or one that is installed and knows no such action - this app's own - ("too old").
void TestReportGame(const std::string& package) { g_test_game = package; }

}  // namespace mm::session
