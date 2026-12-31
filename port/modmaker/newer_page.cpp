// "Newer 2K games": things from WWE 2K24 - and, experimental, from 2K20, 2K22, 2K23 and 2K25 (no real copy was here) - for the Room
// Maker, the Weapon page and the titantrons. The game's folder, or raw files unpacked with any tool: what a file is, is
// read from the file itself (tools/k24_props.py detect), not from the game's name.
#include <algorithm>
#include <functional>

#include "app.h"
#include "editor.h"
#include "json.h"
#include "room_view.h"
#include "svrfmt/weapon.h"
#include "svrfmt/zip_write.h"
#include "tool_run.h"

namespace mm {
namespace newer_page {

namespace {

const wchar_t* kTool = L"k24_props.py";
const char* kKey = "newer2k";  // (the last source, in the settings)

struct Row { std::string key, name, group; };
struct Got { std::string key, file, name, size; int triangles = 0; float height = 0, to_real = 0; };  // (height: a built superstar's own, report.json)  // the thing that was read out

std::wstring g_src;
std::string g_what, g_error, g_use;       // what the source is, in words
// The kinds of thing in the list. Songs and superstars are WWE 2K24's alone, through the 2K24 chat's tools (tools/k24_music.py,
// tools/k24_char.py: they take the game's folder from K24_GAME and print plain text).
enum { kProps, kMovies, kSongs, kStars, kArenas, kKinds };
// (on since 31 Dec 2026: Seth Rollins' 2K24 model played his entrance and a match to its end on fc68553f, whole and right in the pictures; this page's own way there not walked through in a finished build)
constexpr bool kStarsRow = true;
// (on since show 1 was seen in an entrance and part of a match: kit k24_arena_crowd_s on exe_m32, 29 Dec; no match to its end yet)
constexpr bool kArenasRow = true;
int g_arena_detail = 0;                   // the show's 3D detail: 0 thinned to 120,000 points, 1 to 280,000, 2 all of it (k24_arena.py --budget)
int g_arena_crowd = 3;                    // 0 the 2011 arena's own crowd, 1 none, 2 still pictures of 2K24's crowd, 3 the game's moving crowd in the show's own stands (the kind seen in a match: exe_m31 / m32, 29 Dec)
bool g_arena_set_only = false;            // only the show's own set (stage, ramp, screens), not the building
std::vector<Row> g_rows[kKinds];
bool g_listed[kKinds] = {};
int g_kind = 0;
std::string g_picked;
Got g_got;
std::string g_got_error;
char g_find[64] = "";
bool g_looked = false;
bool g_experimental = false;              // (a game nobody has tried this with)
std::vector<std::string> g_report;        // "Check this game": what of it can be read
std::string g_test_item, g_test_do;
int g_test_kind = -1;                    // (the test's kind of list, once the source is known)

std::wstring WorkDir(const std::string& key) {
  std::string n;
  for (char c : key) n += std::isalnum(uint8_t(c)) || c == '-' ? c : '_';
  const size_t tag = std::hash<std::wstring>()(g_src);
  return (fs::path(g_game) / L"Mods" / L".convert" / L"newer" / Wide(n.substr(0, 60) + "_" + std::to_string(tag % 100000))).wstring();
}

bool HasOodle(const fs::path& dir) {  // (oo2core_9_win64.dll in 2K24, another number in others)
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(dir, ec))
    if (Lower(PathStr(e.path().filename())).rfind("oo2core_", 0) == 0) return true;
  return false;
}

// WWE 2K games Steam has installed: 2K24 first, then the newest.
std::vector<std::wstring> SteamGames() {
  std::vector<std::wstring> out;
  wchar_t root[1024];
  DWORD n = sizeof root;
  if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", RRF_RT_REG_SZ, nullptr, root, &n) != ERROR_SUCCESS) return out;
  std::vector<std::wstring> libs = {root};
  Bytes b;
  if (svrfmt::ReadFile(PathStr(fs::path(root) / L"steamapps" / L"libraryfolders.vdf"), b)) {
    const std::string t(b.begin(), b.end());
    for (size_t at = 0; (at = t.find("\"path\"", at)) != std::string::npos;) {
      const size_t a = t.find('"', at + 6), e = a == std::string::npos ? a : t.find('"', a + 1);
      if (e == std::string::npos) break;
      std::string p = t.substr(a + 1, e - a - 1);
      for (size_t k; (k = p.find("\\\\")) != std::string::npos;) p.erase(k, 1);
      libs.push_back(Wide(p)), at = e;
    }
  }
  std::error_code ec;
  for (const auto& l : libs)
    for (const auto& e : fs::directory_iterator(fs::path(l) / L"steamapps" / L"common", ec))
      if (Lower(PathStr(e.path().filename())).rfind("wwe 2k2", 0) == 0 && HasOodle(e.path())) out.push_back(e.path().wstring());
  std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) {
    const auto rank = [](const std::wstring& p) { return std::make_pair(Lower(FileName(p)).find("2k24") != std::string::npos, FileName(p)); };
    return rank(a) > rank(b);
  });
  out.erase(std::unique(out.begin(), out.end()), out.end());
  return out;
}

std::string WhyNot(int code, const Json& j) {
  if (ToolCancelled()) return "Stopped.";
  const std::string e = j["error"].Str();
  return e.empty() ? "It can't be read (exit " + std::to_string(code) + ", see the log)." : e;
}

bool Run(std::vector<std::wstring> args, std::function<void(int, const Json&)> done) {
  args.insert(args.begin() + 1, {L"--src", g_src});
  return RunToolJson(kTool, args, [done](int code, const std::string& text) {
    Json j;
    ParseJson(text, j);
    done(j["ok"].Truthy() ? 0 : code ? code : 1, j);
  });
}

void Convert(const std::string& key);
void ConvertSong(const std::string& key);
void BuildStar(const std::string& key);

void List(int kind) {
  if (g_listed[kind] || Busy() || g_use != "list") return;
  g_listed[kind] = true;
  static const char* const kNames[kKinds] = {"props", "movies", "songs", "characters", ""};
  if (kind == kSongs) {  // (lines "number | owner | title | kind N", " | NO SOUND" on the few the game has no sound for)
    SetEnvironmentVariableW(L"K24_GAME", g_src.c_str());
    RunToolJson(L"k24_music.py", {L"list"}, [src = g_src](int code, const std::string& text) {
      if (src != g_src) return;
      for (size_t at = 0; at < text.size();) {
        const size_t e = std::min(text.find('\n', at), text.size());
        std::string l = text.substr(at, e - at), f[3];
        at = e + 1;
        if (l.find("NO SOUND") != std::string::npos) continue;
        size_t a = 0;
        int n = 0;
        for (; n < 3; ++n) {
          const size_t b = l.find(" | ", a);
          if (b == std::string::npos) break;
          f[n] = l.substr(a, b - a), a = b + 3;
        }
        if (n == 3 && !f[0].empty() && std::isdigit(uint8_t(f[0][0]))) g_rows[kSongs].push_back({f[0], f[2], f[1]});
      }
      if (g_rows[kSongs].empty()) g_error = code ? "The songs can't be read from this game (see the log)." : "This game has no songs where WWE 2K24 has them.";
      Log("newer 2K: " + std::to_string(g_rows[kSongs].size()) + " songs");
    });
    return;
  }
  if (kind == kArenas) {  // (tools/k24_arena.py list: lines "number | set model name | stadium folders"; "-" = no stadium: not a show)
    RunToolJson(L"k24_arena.py", {L"list", g_src}, [src = g_src](int code, const std::string& text) {
      if (src != g_src) return;
      for (size_t at = 0; at < text.size();) {
        const size_t e = std::min(text.find('\n', at), text.size());
        const std::string l = text.substr(at, e - at);
        at = e + 1;
        const size_t a = l.find(" | "), b = a == std::string::npos ? a : l.find(" | ", a + 3);
        if (b == std::string::npos || l.empty() || !std::isdigit(uint8_t(l[0]))) continue;
        std::string name = l.substr(a + 3, b - a - 3), where = l.substr(b + 3);
        while (!where.empty() && (where.back() == '\r' || where.back() == ' ')) where.pop_back();
        if (where.empty() || where == "-") continue;
        std::replace(name.begin(), name.end(), '_', ' ');
        g_rows[kArenas].push_back({l.substr(0, a), name, "Show " + l.substr(0, a)});
      }
      if (g_rows[kArenas].empty()) g_error = code ? "The arenas can't be read from this game (see the log)." : "This game has no arenas where WWE 2K24 has them.";
      Log("newer 2K: " + std::to_string(g_rows[kArenas].size()) + " arenas");
    });
    return;
  }
  Run({L"list", L"--what", Wide(kNames[kind])}, [kind, src = g_src](int code, const Json& j) {
    if (src != g_src) return;
    if (code) return void(g_error = WhyNot(code, j));
    for (const auto& r : j["items"].items) g_rows[kind].push_back({r["key"].Str(), r["name"].Str(), r["group"].Str()});
    Log("newer 2K: " + std::to_string(g_rows[kind].size()) + " " + kNames[kind]);
  });
}

// A source: a folder, an archive or a raw file.
void Open(const std::wstring& src) {
  if (Busy()) return Status("Wait for the running job to finish, then try again.");
  if (!ConvertersReady()) return;
  g_src = src, g_error.clear(), g_what.clear(), g_use.clear(), g_picked.clear(), g_got = Got(), g_got_error.clear(), g_find[0] = 0;
  g_experimental = false, g_report.clear();
  for (int k = 0; k < kKinds; ++k) g_rows[k].clear(), g_listed[k] = false;
  Run({L"detect"}, [src](int code, const Json& j) {
    if (src != g_src) return;
    if (code) return void(g_error = WhyNot(code, j));
    g_what = j["text"].Str(), g_use = j["use"].Str(), g_experimental = j["experimental"].Truthy();
    std::error_code ec;
    if (fs::is_directory(src, ec)) OtherGamePicked(src, kKey);
    if (g_use == "movie") g_kind = 1;
    if (g_use != "list") g_picked = Utf8(src), Convert("");
  });
}

// A game nobody has tried: what of it can be read, as text the player can send.
void CheckGame() {
  Run({L"try"}, [src = g_src](int code, const Json& j) {
    if (src != g_src) return;
    g_report.clear();
    if (code) g_report.push_back(WhyNot(code, j));
    for (const auto& l : j["lines"].items) g_report.push_back(l.Str());
    for (const auto& l : g_report) Log("check: " + l);
  });
}

void ExperimentalSection() {
  ImGui::PushStyleColor(ImGuiCol_Text, kWarn);
  ImGui::TextWrapped("Experimental: nobody has tried this game here yet. Some things may be missing, look wrong or not open.");
  ImGui::PopStyleColor();
  ImGui::BeginDisabled(Busy());
  if (ImGui::Button("Check this game") || (g_test_do == "check" && !Busy())) {
    if (g_test_do == "check") g_test_do.clear();
    CheckGame();
  }
  ImGui::EndDisabled();
  if (g_report.empty()) {
    ImGui::SameLine();
    ImGui::TextDisabled("Tries a little of everything and shows what can be read.");
    return;
  }
  ImGui::SameLine();
  if (ImGui::Button("Copy the result")) {
    std::string t;
    for (const auto& l : g_report) t += l + "\n";
    ImGui::SetClipboardText(t.c_str());
    Status("Copied. Paste it wherever you report it.");
  }
  for (const auto& l : g_report) ImGui::TextWrapped("%s", l.c_str());
}

const Row* RowOf(int kind, const std::string& key) {
  for (const auto& r : g_rows[kind])
    if (r.key == key) return &r;
  return nullptr;
}

// A song as an .mp3 in the work folder (tools/k24_music.py get: its last line is "OK: ..." or "FAILED: ... (why)").
void ConvertSong(const std::string& key) {
  const Row* r = RowOf(kSongs, key);
  const std::string name = r ? r->group + " - " + r->name : key;
  const fs::path out = fs::path(WorkDir("song_" + key)) / (Wide(key) + L".mp3");
  std::error_code ec;
  fs::create_directories(out.parent_path(), ec);
  SetEnvironmentVariableW(L"K24_GAME", g_src.c_str());
  RunToolJson(L"k24_music.py", {L"get", Wide(key), out.wstring()}, [key, name, out](int code, const std::string& text) {
    std::error_code ec2;
    if (code || !fs::exists(out, ec2)) {
      const size_t at = text.rfind("FAILED");
      Log("newer 2K: song " + key + ": " + text);
      // (the decoder is the Mod Maker Tools' own vgmstream: missing only in a broken install)
      if (text.find("vgmstream") != std::string::npos)
        return void(g_got_error = "The song can't be made: the Mod Maker's sound decoder (Mod Maker Tools\\vgmstream) is missing. Install the Mod Maker again, or check Tools.");
      return void(g_got_error = ToolCancelled() ? "Stopped." : at == std::string::npos ? "The song can't be read (see the log)." : "The song can't be read: " + text.substr(at + 8, text.find('\n', at) - at - 8));
    }
    g_got.key = key, g_got.file = PathStr(out), g_got.name = name;
    Log("newer 2K: read " + g_got.file);
  });
}

// A superstar's attire as a 2011 model (tools/k24_char.py build: <out>\ch.pac + report.json; about two minutes).
void BuildStar(const std::string& key) {
  const size_t bar = key.find('|');
  const Row* r = RowOf(kStars, key);
  const fs::path tmpl = fs::path(g_game) / L"pac" / L"ch" / L"ch104.pac", out = WorkDir("star_" + key);
  std::error_code ec;
  if (bar == std::string::npos) return;
  if (!fs::exists(tmpl, ec)) return void(g_got_error = "The game's own ch104.pac is missing (pac\\ch): it is the pattern a model is built on.");
  if (!HasOodle(g_src)) return void(g_got_error = "A superstar needs the game's own folder, not unpacked files.");
  fs::create_directories(out, ec);
  SetEnvironmentVariableW(L"K24_GAME", g_src.c_str());
  const std::string name = r ? r->group + (r->name == "Default Attire" ? "" : " (" + r->name + ")") : key;
  Status("Building " + name + ": about two minutes.");
  RunTool(L"k24_char.py", {L"build", Wide(key.substr(0, bar)), Wide(key.substr(bar + 1)), out.wstring(), L"--template", tmpl.wstring()}, [key, name, out](int code) {
    std::error_code ec2;
    fs::remove_all(out / L"work", ec2);  // (the builder's own scratch: model.json and pictures)
    if (code || !fs::exists(out / L"ch.pac", ec2)) return void(g_got_error = "The model didn't build (see the log).");
    g_got.key = key, g_got.file = PathStr(out / L"ch.pac"), g_got.name = name;
    // (report.json "height": the size he had in 2K24 against the 2011-sized model the builder makes - the mod's height=;
    // an older builder has no such key: 1.00)
    Bytes rep;
    Json j;
    if (svrfmt::ReadFile(PathStr(out / L"report.json"), rep) && ParseJson(std::string(rep.begin(), rep.end()), j) && j["height"].n > 0) g_got.height = float(j["height"].n);
    // ("k24" to_real: his real height from 2K24's roster table against the model as built - 2K24's files hold everyone
    // at one size. The Superstar page makes the height= of it for the base in use.)
    g_got.to_real = float(j["k24"]["to_real"].n);
    Status("Built: " + name + ".");
    Log("newer 2K: built " + g_got.file);
  });
}

// A show's arena on a 2011 arena file (tools/k24_arena.py build: the host keeps its ring, lights and cameras).
constexpr int kArenaHost = 1;  // (RAW: the host the tool was measured on)
void BuildArena(const std::string& key) {
  if (Busy()) return Status("Wait for the running job to finish, then try again.");
  const fs::path out = WorkDir("arena_" + key + (g_arena_set_only ? "_set" : "") + (g_arena_detail ? "_d" + std::to_string(g_arena_detail) : std::string()) + "_c" + std::to_string(g_arena_crowd));
  std::error_code ec;
  if (!HasOodle(g_src)) return void(g_got_error = "An arena needs the game's own folder, not unpacked files.");
  fs::create_directories(out, ec);
  g_got = Got(), g_got_error.clear();
  static const wchar_t* const kCrowd[4] = {L"host", L"none", L"flat", L"game"};
  std::vector<std::wstring> a = {L"build", g_src, Wide(key), g_game, (out / L"arena.pac").wstring(), L"--host", std::to_wstring(kArenaHost),
                                 L"--picture", (out / L"arena.png").wstring(), L"--crowd", kCrowd[std::clamp(g_arena_crowd, 0, 3)]};
  if (g_arena_set_only) a.push_back(L"--set-only");
  if (g_arena_detail) a.push_back(L"--budget"), a.push_back(g_arena_detail == 1 ? L"280000" : L"0");
  Status("Building show " + key + "'s arena: about seven minutes.");
  RunTool(L"k24_arena.py", a, [key, out](int code) {
    std::error_code ec2;
    if (code || !fs::exists(out / L"arena.pac", ec2)) return void(g_got_error = "The arena didn't build (see the log).");
    g_got.key = key, g_got.file = PathStr(out / L"arena.pac"), g_got.name = "WWE 2K24 show " + key;
    Status("Built: " + g_got.name + ".");
    Log("newer 2K: built " + g_got.file);
  });
}

void ArenaToPage() {
  Bytes pac;
  if (!svrfmt::ReadFile(g_got.file, pac)) return Status("The built arena can't be read.");
  const fs::path picture = fs::path(Wide(g_got.file)).parent_path() / L"arena.png";
  std::error_code ec;
  arena_page::SetArenaFromPac(pac, kArenaHost, g_got.name, "WWE 2K24", true, fs::exists(picture, ec) ? picture.wstring() : L"");
  // (no crowd, or the picture crowd on the seats: the 2011 arena's own crowd and the game's far crowd would float in
  // the bowl, so both are off in the project - manifest crowd=0 and crowd.far=0, the two lines the builder prints for
  // these choices; the player can turn them on again)
  if (g_arena_crowd == 3) {
    // (the show's seating areas are in the arena file and the game's far crowd sits in them: manifest crowd=0 and
    // crowd.far=1, as the builder prints; with the far crowd off the stands would be empty)
    editor::Light().crowd = false, editor::Light().crowd_far = 1;
    Status("The game's moving crowd sits in the show's own stands: keep the far crowd on (Lighting > Crowd).");
  } else if (g_arena_crowd != 0) {
    editor::Light().crowd = false, editor::Light().crowd_far = 0;
    Status(g_arena_crowd == 2 ? "Its crowd is pictures on the seats, so the arena's own crowd and the far crowd are switched off (Lighting > Crowd)."
                              : "No crowd: the arena's own crowd and the far crowd are switched off (Lighting > Crowd).");
  }
}

// The choices before an arena is built (the list's pick only names it).
void ArenaChoices() {
  const Row* row = RowOf(kArenas, g_picked);
  ImGui::Text("WWE 2K24 show %s%s%s", g_picked.c_str(), row ? ": " : "", row ? row->name.c_str() : "");
  ImGui::PushStyleColor(ImGuiCol_Text, kWarn);
  ImGui::TextWrapped("New: only show 1 has been seen in the game, in an entrance and part of a match, with the moving crowd. Other shows may not look right, and the other crowd choices are untested.");
  ImGui::PopStyleColor();
  ImGui::TextWrapped("It is built on the game's RAW arena, which keeps its ring, lights and cameras. The stage, the ramp, the screens and the building are the show's.");
  ImGui::SetNextItemWidth(320 * g_scale);
  ImGui::Combo("Crowd", &g_arena_crowd, "The 2011 arena's own crowd\0No crowd\0Still pictures of the 2K24 crowd\0Moving crowd in the show's own stands (best)\0");
  Hint("The game seats its moving crowd the same way in every arena, so it can't sit in the new stands.\n\nIts own crowd: where RAW's crowd sits, which may be in the air or in a wall here.\n"
       "No crowd: empty seats.\nStill pictures: 2K24's own people as flat pictures along every seat row; they don't move.");
  ImGui::Checkbox("Only the show's own set (no building, no stands)", &g_arena_set_only);
  ImGui::SetNextItemWidth(320 * g_scale);
  ImGui::Combo("3D detail", &g_arena_detail, "Light (every device)\0More (every device, slower on phones)\0All of it (may be too big for the game)\0");
  if (g_arena_detail == 2) ImGui::TextWrapped("It may run slowly or not load on phones, the Switch and older PCs. Where a device has no room for it, the game plays its own arena instead.");
  PushAccent();
  ImGui::BeginDisabled(Busy());
  if (ImGui::Button("Build it", ImVec2(300 * g_scale, 0)) || (g_test_do == "build" && !Busy())) g_test_do = g_test_do == "build" ? "arena" : g_test_do, BuildArena(g_picked);
  ImGui::EndDisabled();
  PopAccent();
}

// The song among the player's own music (<game>\Music: CREATE AN ENTRANCE's user playlist and the jukebox read it).
void AddToMusic() {
  std::string n;
  for (char c : g_got.name) n += std::strchr("\\/:*?\"<>|", c) ? '_' : c;
  std::error_code ec;
  const fs::path dir = fs::path(g_game) / L"Music";
  fs::create_directories(dir, ec);
  // (a file of that name that is another song - the player's own - is never written over: the new one gets a number;
  // the same song again, by its size, is left as it is)
  fs::path to = dir / (Wide(n) + L".mp3");
  const auto size = fs::file_size(Wide(g_got.file), ec);
  for (int k = 2; k < 100 && fs::exists(to, ec); ++k) {
    if (fs::file_size(to, ec) == size) return Status("It is in your music already: Music\\" + PathStr(to.filename()));
    to = dir / (Wide(n) + L" (" + std::to_wstring(k) + L").mp3");
  }
  if (fs::exists(to, ec)) return Status("There are too many songs of that name in the Music folder.");
  fs::copy_file(Wide(g_got.file), to, fs::copy_options::none, ec);
  Status(ec ? "The game's Music folder can't be written to."
            : "Added: Music\\" + PathStr(to.filename()) + ". Pick it in CREATE AN ENTRANCE > MUSIC > USER PLAYLIST, or as a theme on the Superstar page.");
}

void SaveSong() {
  static const COMDLG_FILTERSPEC kMp3[1] = {{L"Music (*.mp3)", L"*.mp3"}};
  const std::wstring to = PickFile(true, L"Save the song", kMp3, 1, L"mp3", (Wide(g_got.name) + L".mp3").c_str());
  if (to.empty()) return;
  std::error_code ec;
  fs::copy_file(Wide(g_got.file), to, fs::copy_options::overwrite_existing, ec);
  Status(ec ? "It can't be saved there." : "Saved: " + Utf8(to));
}

void Convert(const std::string& key) {
  if (Busy()) return Status("Wait for the running job to finish, then try again.");
  g_got = Got(), g_got_error.clear();
  if (!key.empty() && g_kind == kSongs) return ConvertSong(key);
  if (!key.empty() && g_kind == kStars) return BuildStar(key);
  if (!key.empty() && g_kind == kArenas) return;  // (an arena is built by its own button: it takes minutes)
  std::vector<std::wstring> a = {L"convert", L"--out", WorkDir(key.empty() ? FileName(g_src) : key)};
  if (!key.empty()) a.insert(a.end(), {L"--what", g_kind ? L"movies" : L"props", L"--item", Wide(key)});
  Run(a, [key](int code, const Json& j) {
    if (code) return void(g_got_error = WhyNot(code, j));
    g_got.key = key, g_got.file = j["file"].Str(), g_got.name = j["name"].Str(), g_got.triangles = j["triangles"].Int();
    if (g_got.name.empty()) g_got.name = PathStr(fs::path(Wide(g_got.file)).stem());
    const auto& s = j["size"].items;
    char b[80];
    if (s.size() == 3) std::snprintf(b, sizeof b, "%.2f m wide, %.2f m high, %.2f m deep", s[0].n, s[1].n, s[2].n), g_got.size = b;
    if (!j["missing"].items.empty()) Status("One of its pictures is not in these files: that part stays plain.");
    Log("newer 2K: read " + g_got.file);
  });
}

// ---- where it goes

// The stock weapon a prop is handled like, by its name: a word in both names - it is laid over that one then. Anything else is held
// at its own origin, the hand in both games.
int LikeOf(const std::string& name, bool& lay_over) {
  static const struct { const char* word; const char* stock; } kWords[] = {
      {"chair", "chair"}, {"table", "table"}, {"ladder", "ladder"}, {"stair", "stair"}, {"trash", "trash"}, {"bat", "bat"}, {"mop", "mop"}, {"tire", "tire"},
      {"belt", "belt"}, {"title", "belt"}, {"guitar", "guitar"}, {"crutch", "crutch"}, {"extinguisher", "extinguisher"},
      {"shinai", "kendo"}, {"kendo", "kendo"}, {"sledge", "sledge"}, {"hammer", "sledge"}};
  std::vector<svrfmt::StockWeapon> all;
  lay_over = false;
  svrfmt::StockWeapons(PathStr(fs::path(g_game) / L"pac" / L"bg" / L"bgEtc.pac"), all);
  const auto find = [&](const std::string& word) {
    for (const auto& w : all)
      if (Lower(w.name).find(word) != std::string::npos) return w.id;
    return -1;
  };
  for (const auto& k : kWords)
    if (Lower(name).find(k.word) != std::string::npos)
      if (const int id = find(k.stock); id >= 0) return lay_over = true, id;
  const int bat = find("bat");
  return bat >= 0 ? bat : all.empty() ? 4 : all[0].id;
}

// The Weapon page opens it as a project of its own (its unsaved one stays asked for, as with any project).
void MakeWeapon() {
  bool lay = false;
  const int like = LikeOf(g_got.name, lay);
  std::string t = "svrproj=1\ntype=weapon\nname=" + g_got.name.substr(0, 40) + "\nversion=1.0\nlike=" + std::to_string(like) + "\nmodel=file\nstock=" + std::to_string(like) +
                  "\nfile=weapon/model.obj\nfit=" + (lay ? "1" : "0") + "\nobj_unit=0\nshape=1 0 0 0 0 0 0\npicture_max=256\nbreak_hits=-1\nsounds=0\npool=0\n";
  std::vector<ZipEntry> files;
  std::error_code ec;
  int n = 0;
  for (const auto& e : fs::directory_iterator(fs::path(Wide(g_got.file)).parent_path(), ec)) {
    const std::string ext = Lower(PathStr(e.path().extension())), name = PathStr(e.path().filename());
    Bytes b;
    if ((ext != ".obj" && ext != ".mtl" && ext != ".png") || !svrfmt::ReadFile(PathStr(e.path()), b)) continue;
    if (ext == ".obj") {
      files.push_back({"weapon/model.obj", b});
    } else {
      files.push_back({"weapon/" + name, b});
      t += "model_picture" + std::to_string(n++) + "=weapon/" + name + "\n";
    }
  }
  files.insert(files.begin(), ZipEntry{"project.txt", Bytes(t.begin(), t.end())});
  const fs::path out = fs::path(g_got.file.empty() ? L"" : Wide(g_got.file)).replace_extension(L".svrproj");
  if (!svrfmt::WriteFile(PathStr(out), ZipWrite(files))) return Status("The Mods folder can't be written to.");
  if (!ProjectOpen(out.wstring())) return;
  ProjectUnname();
  Status(g_got.name + " is on the Weapons page. Choose which weapon it acts like, then save it as a mod.");
}

void SaveMovie() {
  static const COMDLG_FILTERSPEC kMp4[1] = {{L"Video (*.mp4)", L"*.mp4"}};
  const std::wstring to = PickFile(true, L"Save the movie", kMp4, 1, L"mp4", (fs::path(Wide(g_got.file)).stem().wstring() + L".mp4").c_str());
  if (to.empty()) return;
  std::vector<std::wstring> a = {Wide(g_got.file), to};
  if (!g_settings.bink2_tool.empty()) a.insert(a.end(), {L"--tool", g_settings.bink2_tool});
  RunToolJson(L"bink2_convert.py", a, [to](int code, const std::string& text) {
    std::error_code ec;
    if (code == 0 && fs::exists(to, ec)) return Status("Saved: " + Utf8(to) + ". Pick it as a titantron on the Superstar page or under Media > Titantron videos.");
    Log("bink2: " + text);
    Json j;
    ParseJson(text, j);
    g_got_error = code == 3 ? "These movies need RAD Video Tools, a free program from radgametools.com. Install it, then press the button again."
                            : "The movie didn't convert: " + (j["error"].Str().empty() ? "see the log." : j["error"].Str());
  });
}

void DrawGot() {
  if (!g_got_error.empty()) {
    ImGui::PushStyleColor(ImGuiCol_Text, kWarn);
    ImGui::TextWrapped("%s", g_got_error.c_str());
    ImGui::PopStyleColor();
  }
  if (g_picked.empty()) return ImGui::TextDisabled("Pick something from the list to see it here.");
  if (g_kind == kArenas && g_got.file.empty()) return ArenaChoices();
  if (g_got.file.empty()) {
    if (g_got_error.empty()) ImGui::TextDisabled("Reading it ...");
    return;
  }
  const std::string ext = Lower(PathStr(fs::path(Wide(g_got.file)).extension()));
  const ImVec2 wide(300 * g_scale, 0);
  ImGui::TextUnformatted(g_got.name.c_str());
  if (ext == ".obj" || ext == ".png") {
    if (ext == ".obj") {
      ImGui::TextDisabled("%s, %d triangles", g_got.size.c_str(), g_got.triangles);
      const float s = std::clamp(std::min(ImGui::GetContentRegionAvail().x, ImGui::GetContentRegionAvail().y - 140 * g_scale), 120 * g_scale, 460 * g_scale);
      if (const ImTextureID id = room_view::Thumb(g_got.file, 512)) ImGui::Image(id, ImVec2(s, s));
      else ImGui::Dummy(ImVec2(s, s));
    }
    PushAccent();
    if (ImGui::Button(ext == ".obj" ? "Put it in my room" : "Hang it in my room as a poster", wide) || g_test_do == "room") {
      g_test_do.clear();
      room_page::AddFile(Wide(g_got.file));
      GoTo(PageId::kRooms);
    }
    PopAccent();
    if (ext != ".obj") return;
    if (ImGui::Button("Make it a weapon", wide) || g_test_do == "weapon") g_test_do.clear(), MakeWeapon();
    if (g_got.triangles > 20000) ImGui::TextWrapped("It is very detailed: fine once in a room, too heavy for a weapon.");
  } else if (ext == ".mp3") {
    ImGui::TextDisabled("A song, as an .mp3 at the level of the game's own themes.");
    PushAccent();
    if (ImGui::Button("Add it to my music", wide) || g_test_do == "music") g_test_do.clear(), AddToMusic();
    PopAccent();
    if (ImGui::Button("Save it as an .mp3...", wide)) SaveSong();
    ImGui::TextWrapped("For your own game. The song stays the game maker's: a mod you share must not carry it.");
  } else if (ext == ".pac" && Lower(FileName(Wide(g_got.file))) == "arena.pac") {
    ImGui::PushStyleColor(ImGuiCol_Text, kWarn);
    ImGui::TextWrapped("New: show 1 has been seen in an entrance and part of a match, no match to its end yet. The hall is paler than a 2011 arena, the people near the ring are dark in entrances, some ringside chairs stay empty and the side stage panels can look wrong.");
    ImGui::PopStyleColor();
    PushAccent();
    if (ImGui::Button("Open it on the Arena page", wide) || g_test_do == "arena") g_test_do.clear(), ArenaToPage();
    PopAccent();
    if (ImGui::Button("Other choices...", wide)) g_got = Got();
  } else if (ext == ".pac") {
    ImGui::PushStyleColor(ImGuiCol_Text, kWarn);
    ImGui::TextWrapped("Untested: a WWE 2K24 superstar has not been seen in a match yet. Hair, face and size may be wrong.");
    ImGui::PopStyleColor();
    PushAccent();
    if (ImGui::Button("Open it on the Superstar page", wide) || g_test_do == "star") {
      g_test_do.clear();
      star_page::SetModel(Wide(g_got.file));
      if (g_got.height > 0) star_page::SetHeight(g_got.height);
      if (g_got.to_real > 0) star_page::SetRealSize(g_got.to_real);
      GoTo(PageId::kStar);
    }
    PopAccent();
  } else {
    ImGui::TextDisabled("A movie, for a titantron.");
    PushAccent();
    if (ImGui::Button("Save it as a video (.mp4)...", wide)) SaveMovie();
    PopAccent();
  }
}

}  // namespace

// A raw model anywhere else in the Mod Maker (dropped on the Room Maker): done(the .obj's path, or "" and why).
bool ConvertRaw(const std::wstring& file, std::function<void(std::wstring, std::string)> done) {
  if (Busy()) return Status("Wait for the running job to finish, then drop the file again."), false;
  if (!ConvertersReady()) return false;
  const size_t tag = std::hash<std::wstring>()(file);
  const std::wstring out = (fs::path(g_game) / L"Mods" / L".convert" / L"newer" / (fs::path(file).stem().wstring() + L"_" + std::to_wstring(tag % 100000))).wstring();
  return RunToolJson(kTool, {L"convert", L"--src", file, L"--out", out}, [done](int code, const std::string& text) {
    Json j;
    ParseJson(text, j);
    const bool ok = j["ok"].Truthy();
    done(ok ? Wide(j["file"].Str()) : L"", ok ? "" : WhyNot(code, j));
  });
}

void Draw() {
  Heading("Newer 2K games", "Props, movies and songs from WWE 2K24 for your rooms, weapons, titantrons and themes. WWE 2K20, 2K22, 2K23 and 2K25: experimental.");
  if (g_game.empty()) return ImGui::TextUnformatted("Set the game folder first.");
  if (!g_looked && !Busy()) {
    g_looked = true;
    if (const std::wstring last = OtherGameStart(kKey); g_src.empty()) {
      std::error_code ec;
      const auto& v = g_settings.other_game;
      if (std::any_of(v.begin(), v.end(), [](const auto& e) { return e.first == kKey; }) && fs::is_directory(last, ec)) Open(last);
      else if (const auto steam = SteamGames(); !steam.empty()) Open(steam[0]);
    }
  }
  ImGui::BeginGroup();
  if (ImGui::Button("Game folder...", ImVec2(150 * g_scale, 0)))
    if (const auto f = PickFolder(L"The game's folder (the one with the bakedfile .cak files), or a folder of unpacked files", g_src); !f.empty()) Open(f);
  ImGui::SameLine();
  static const COMDLG_FILTERSPEC kRaw[2] = {{L"Raw game files", L"*.mdl;*.tex;*.dds;*.bk2;*.cak"}, {L"Everything", L"*.*"}};
  if (ImGui::Button("Raw file...", ImVec2(150 * g_scale, 0)))
    if (const auto f = PickFile(false, L"A file from a newer 2K game", kRaw, 2); !f.empty()) Open(f);
  ImGui::SameLine();
  Hint("The game's own folder is the easy way.\n\nRaw files are for games the Mod Maker can't open itself, like WWE 2K26: unpack them with any tool, then pick the "
       "folder or one file (.mdl, .tex, .dds, .bk2). A model finds its materials and pictures in the folder it lies in.\n\nOr drop the folder or file on this page.");
  if (!g_src.empty()) {
    ImGui::TextUnformatted(Utf8(g_src).c_str());
    if (!g_what.empty()) ImGui::SameLine(), ImGui::TextDisabled("(%s)", g_what.c_str());
    if (g_experimental) ExperimentalSection();
  }
  if (!g_error.empty()) {
    ImGui::PushStyleColor(ImGuiCol_Text, kBad);
    ImGui::TextWrapped("%s", g_error.c_str());
    ImGui::PopStyleColor();
  }
  ImGui::EndGroup();
  ImGui::Dummy(ImVec2(0, 6 * g_scale));
  ImGui::BeginChild("newer_all", ImVec2(0, 0), false);
  if (g_use == "list") {
    // (songs and superstars: WWE 2K24's own folder only - the two tools open the game's archives themselves)
    std::error_code dir_ec;
    const bool k24 = !g_experimental && fs::is_directory(g_src, dir_ec) && HasOodle(g_src);
    static const char* const kLabel[kKinds] = {"Props", "Movies", "Songs", "Superstars", "Arenas"};
    for (int k = 0; k < kKinds; ++k) {
      if ((k == kSongs && !k24) || (k == kStars && !(k24 && (kStarsRow || g_kind == kStars))) || (k == kArenas && !(k24 && (kArenasRow || g_kind == kArenas)))) continue;
      if (k) ImGui::SameLine();
      if (ImGui::RadioButton(kLabel[k], g_kind == k)) g_kind = k, g_picked.clear(), g_got = Got(), g_got_error.clear();
    }
    if (!k24 && g_kind >= kSongs) g_kind = kProps;
    if (g_test_kind >= 0 && k24) g_kind = g_test_kind, g_test_kind = -1;
    List(g_kind);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(240 * g_scale);
    ImGui::InputTextWithHint("##find", g_kind == kSongs ? "Find: a superstar, a title ..." : g_kind == kStars ? "Find: a superstar ..." : g_kind == kArenas ? "Find: a show's number ..." : "Find: chair, car, table ...", g_find, sizeof g_find);
    std::vector<const Row*> shown;
    const std::string want = Lower(g_find);
    for (const auto& r : g_rows[g_kind])
      if (want.empty() || Lower(r.name + " " + r.group).find(want) != std::string::npos) shown.push_back(&r);
    ImGui::SameLine();
    ImGui::TextDisabled("%d", int(shown.size()));
    const float left = std::clamp(ImGui::GetContentRegionAvail().x * 0.42f, 280 * g_scale, 520 * g_scale);
    BeginPane("newer_list", ImVec2(left, 0), true);
    if (g_rows[g_kind].empty()) ImGui::TextDisabled(Busy() ? "Looking ..." : g_kind == kSongs ? "There are no songs here." : g_kind == kStars ? "There are no superstars here." : g_kind == kArenas ? "There are no arenas here." : g_kind ? "There are no movies here." : "There are no props here.");
    ImGuiListClipper clip;
    clip.Begin(int(shown.size()));
    while (clip.Step())
      for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
        const Row& r = *shown[size_t(i)];
        ImGui::PushID(i);
        const std::string text = r.group.empty() ? r.name : r.group + " / " + r.name;
        if (ImGui::Selectable(text.c_str(), g_picked == r.key) && g_picked != r.key) {
          if (Busy()) Status("One moment: still reading.");
          else g_picked = r.key, Convert(r.key);
        }
        ImGui::PopID();
      }
    EndPane();
    ImGui::SameLine();
    if (!g_test_item.empty() && !Busy() && !g_rows[g_kind].empty()) g_picked = g_test_item, g_test_item.clear(), Convert(g_picked);
  } else if (g_src.empty()) {
    ImGui::TextUnformatted("Pick the game's folder to start: WWE 2K24, or one of the others.");
  }
  ImGui::BeginChild("newer_got", ImVec2(0, 0), false);
  if (g_use.empty()) {
    if (!g_src.empty() && g_error.empty()) ImGui::TextDisabled("Looking at it ...");
  } else {
    DrawGot();
  }
  ImGui::EndChild();
  ImGui::EndChild();
  if (std::vector<std::wstring> dropped; DroppedOnLastItem(dropped) && !dropped.empty()) Open(dropped[0]);
}

// Test aid --newer-test "<source>[;<item>[;room | weapon]]"
void TestStart(const std::wstring& spec) {
  if (spec.empty()) return;
  const std::string s = Utf8(spec);
  const size_t a = s.find(';'), b = a == std::string::npos ? a : s.find(';', a + 1);
  g_looked = true;
  if (a != std::string::npos) g_test_item = s.substr(a + 1, b == std::string::npos ? b : b - a - 1);
  if (b != std::string::npos) g_test_do = s.substr(b + 1);
  if (g_test_item == "check") g_test_item.clear(), g_test_do = "check";
  if (g_test_item.rfind("song:", 0) == 0) g_test_item.erase(0, 5), g_test_kind = kSongs;  // ("<game>;song:<number>[;music]")
  if (g_test_item.rfind("star:", 0) == 0) g_test_item.erase(0, 5), g_test_kind = kStars;
  // ("<game>;arena:<show number>;build[:<crowd 0-2>]": picks it, builds it, opens it on the Arena page)
  if (g_test_item.rfind("arena:", 0) == 0) g_test_item.erase(0, 6), g_test_kind = kArenas;
  if (g_test_do.rfind("build:", 0) == 0) g_arena_crowd = std::clamp(std::atoi(g_test_do.c_str() + 6), 0, 3), g_test_do = "build";  // ("<game>;star:<character>|<attire>[;star]")
  Open(Wide(s.substr(0, a)));
}

}  // namespace newer_page
}  // namespace mm
