// The Mod Maker on Android: app.cpp's other side - what app.cpp fences with #ifdef _WIN32 (the GPU device, pictures,
// the file dialogs, writing a mod's files, the game, the window and main), here over the Android shell (shell.h).
// Included at the end of app.cpp, so it sees app.cpp's own internals exactly as wWinMain does.
#include <cerrno>
#include <cstdlib>

#include <SDL3/SDL_main.h>  // (SDL's activity starts the program at SDL_main: this header gives main that name)

#include "android/ask.h"
#include "android/d3d11_gles.h"
#include "android/file_picker.h"
#include "android/shell.h"
#include "android/tools_setup.h"
extern "C" {
#include "../../launcher/caw_import.h"
}

namespace mm {

// ---------------------------------------------------------------- pictures

ImTextureID Tex(ID3D11ShaderResourceView* v) { return ImTextureID(uintptr_t(d3d::TextureOf(v))); }

// (as on Windows; the stand-in device takes pixels on any thread and makes the GL texture at first use)
ID3D11ShaderResourceView* MakeTexture(const Image& img) {
  if (img.rgba.empty() || !g_dev) return nullptr;
  if (img.w <= 0 || img.h <= 0 || img.rgba.size() < size_t(img.w) * size_t(img.h) * 4) return nullptr;
  D3D11_TEXTURE2D_DESC td = {};
  td.Width = UINT(img.w);
  td.Height = UINT(img.h);
  td.MipLevels = 1;
  td.ArraySize = 1;
  td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  td.SampleDesc.Count = 1;
  td.Usage = D3D11_USAGE_DEFAULT;
  td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
  D3D11_SUBRESOURCE_DATA sd = {img.rgba.data(), UINT(img.w * 4), 0};
  ID3D11Texture2D* tex = nullptr;
  ID3D11ShaderResourceView* srv = nullptr;
  if (SUCCEEDED(g_dev->CreateTexture2D(&td, &sd, &tex))) {
    g_dev->CreateShaderResourceView(tex, nullptr, &srv);
    tex->Release();
  }
  return srv;
}

// ---------------------------------------------------------------- file dialogs (the touch file picker)

namespace {
android::PickOptions PickOpts(const wchar_t* title, const COMDLG_FILTERSPEC* spec, UINT nspec, const std::wstring& start) {
  android::PickOptions o;
  o.title = title ? Utf8(title) : "";
  for (UINT i = 0; spec && i < nspec; ++i) o.pattern += (o.pattern.empty() ? "" : ";") + Utf8(spec[i].pszSpec);
  // (where pictures are asked for, a phone's own photo kinds are offered too: PhotoAsPng turns them into PNG)
  if (o.pattern.find("*.jpg") != std::string::npos) o.pattern += ";*.heic;*.heif;*.webp";
  // (a file's folder, or the folder itself, as the Windows dialog opens)
  std::error_code ec;
  if (!start.empty() && fs::exists(start, ec)) o.start = PathStr(fs::is_directory(start, ec) ? fs::path(start) : fs::path(start).parent_path());
  return o;
}

// A picked photo (JPEG, HEIC, WebP) as a PNG in the app's own folder, turned the way its rotation tag says: the
// converters' Pillow reads PNG only here, and the pages' own reader knows nothing of HEIC or of the tag. Every other
// file is handed on as it is; so is a photo Android itself can't read.
std::wstring PhotoAsPng(const std::string& file) {
  const std::string ext = Lower(PathStr(fs::path(file).extension()));
  if (ext != ".jpg" && ext != ".jpeg" && ext != ".heic" && ext != ".heif" && ext != ".webp") return Wide(file);
  std::error_code ec;
  const fs::path dir = fs::path(android::OwnFolder()) / "tmp" / "photos";
  fs::create_directories(dir, ec);
  uint32_t h = 2166136261u;
  for (char c : file + "|" + std::to_string(int64_t(fs::file_size(file, ec))) + "|" +
                    std::to_string(int64_t(fs::last_write_time(file, ec).time_since_epoch().count())))
    h = (h ^ uint8_t(c)) * 16777619u;
  char tag[16];
  std::snprintf(tag, sizeof tag, "_%08x", h);
  const fs::path png = dir / (PathStr(fs::path(file).stem()) + tag + ".png");
  if (!fs::exists(png, ec) && !android::PictureToPng(file, png.string())) {
    Log("photo: Android could not read " + file + " (handed on as it is)");
    return Wide(file);
  }
  Log("photo: " + file + " -> " + png.string());
  return Wide(png.string());
}
}  // namespace

std::wstring PickFile(bool save, const wchar_t* title, const COMDLG_FILTERSPEC* spec, UINT nspec, const wchar_t* def_ext,
                      const wchar_t* def_name, const std::wstring& start) {
  if (g_behind) return BehindPick("file", title, start);
  android::PickOptions o = PickOpts(title, spec, nspec, start);
  if (def_ext) o.extension = Utf8(def_ext);
  if (def_name) o.name = Utf8(def_name);
  return save ? Wide(android::PickSave(o)) : PhotoAsPng(android::PickOpen(o));
}

std::vector<std::wstring> PickFiles(const wchar_t* title, const COMDLG_FILTERSPEC* spec, UINT nspec) {
  std::vector<std::wstring> out;
  for (const std::string& f : android::PickOpenMany(PickOpts(title, spec, nspec, {}))) out.push_back(PhotoAsPng(f));
  return out;
}

std::wstring PickFolder(const wchar_t* title, const std::wstring& start) {
  if (g_behind) return BehindPick("folder", title, start);
  return Wide(android::PickFolder(PickOpts(title, nullptr, 0, start)));
}

// ---------------------------------------------------------------- installing a mod's files

// (no way to ask Android which app holds a file open)
std::string WhoHolds(const fs::path&) { return ""; }

namespace {
// An error (errno) on `path`, in plain words.
std::string Explain(DWORD err, const fs::path& path, const fs::path& dir) {
  switch (int(err)) {
    case EACCES:
    case EPERM:
    case EROFS:
      return "Android did not let the Mod Maker write into " + PathStr(dir) + ". Allow \"All files access\" for the Mod Maker in "
             "Android's settings (Apps > Special app access), then install again.";
    case ENOSPC:
    case EDQUOT:
      return "The phone's storage is full: free some space and install again.";
    case ENAMETOOLONG:
      return "The file name is too long for Android: " + FileName(path.wstring()) + ".";
    case EBUSY:
    case ETXTBSY:
      return FileName(path.wstring()) + " is in use: close the game and install again.";
    case ENOTEMPTY:
    case EEXIST:
      return "The mod's old folder could not be moved away (" + PathStr(dir) + "): close the game and install again.";
    default:
      return "Android couldn't write " + PathStr(path) + ": " + std::strerror(int(err)) + ".";
  }
}

bool WriteOne(const fs::path& path, const Bytes& data, DWORD& err) {
  std::error_code ec;
  fs::create_directories(path.parent_path(), ec);
  errno = 0;
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return err = DWORD(errno), false;
  const bool wrote = data.empty() || std::fwrite(data.data(), 1, data.size(), f) == data.size();
  err = wrote ? 0 : DWORD(errno);
  if (std::fclose(f) != 0 && wrote) return err = DWORD(errno), false;
  return wrote;
}
}  // namespace

// ---------------------------------------------------------------- the game

// "May be running" (shell.h): the game's log was written a moment ago and nobody said it is closed since.
bool GameRunning() { return android::GameMayBeRunning(); }

// The game is its own app: it is brought to the front. Nothing can be handed to it this way, so a test's settings
// (extra_env) are not passed on; the log says so.
void StartGame(const std::wstring& extra_env) {
  if (!extra_env.empty()) Log("start game: these settings can't be handed to the game's app on Android: " + Utf8(extra_env));
  if (g_behind) {
    Log("(test: would start the game)");
    return;
  }
  android::StartGameApp();
  Status("Opening the game. If nothing happens, open it from the home screen.");
}

// "New" and "Open" on a page with unsaved work (app.cpp's MayDropProject): 0 save, 1 don't save, 2 cancel.
int AskSaveFirst(const std::string& what) { return android::Ask("SvR2011 Mod Maker", what, {"Save", "Don't save", "Cancel"}); }

}  // namespace mm

// ---------------------------------------------------------------- the window and main

namespace {

bool g_started_pages = false;  // the part of the start that needs nothing from shared storage is done
bool g_open_anyway = false;    // the user went on without file access
int g_game_look = 0;           // frames until the game folder is looked for again
std::string g_open_later;      // a mod handed over by "Open with" before the pages were ready

// The game folder: the one in the settings, else where the game's app keeps it.
void FindGame() {
  if (!g_game.empty()) return;
  std::wstring dir = g_settings.game;
  if (dir.empty() || !fs::exists(fs::path(dir) / L"pac" / L"bg")) dir = Wide(android::GameFolder());
  if (dir.empty() || !fs::exists(fs::path(dir) / L"pac" / L"bg")) return;
  g_game = dir;
  for (auto& a : g_arenas) a.tile.Clear();
  if (LoadBanners()) Status("Game folder: " + Utf8(g_game));
  else Status("The game folder's menu files could not be read: " + Utf8(g_game));
  Log("game folder: " + Utf8(g_game));
}

// Test aid, the phone's stand-in for the Windows command line: <app files>/modmaker/test_start.txt, read once at
// start and removed - lines "page=<name>", "title-test=<spec file>", "test-title-save=<file>" (the same test aids
// as --page, --title-test and --test-title-save in wWinMain). No such file: nothing happens.
bool g_orders_page = false;
// More lines, run one after another once the converters are in place: "run-tool=<script>,<arg>,<arg>..." (wWinMain's
// --run-tool: a Python tool through RunTool, its output in the log), "shrink-movie=<in>,<out.mp4>" (ShrinkMovie, as
// the pages call it), "make-bink=<video or picture>,<out.bik>" (the entrance movie maker). And "open=<.svrmod>" opens
// a saved mod as "Open..." does.
std::vector<std::string> g_orders_tools;
}  // namespace
namespace mm::session {
void TestReportGame(const std::string& package);  // (report_android.cpp)
}
namespace audio_out {  // (media_ndk.cpp's test aids)
void TestGain(float gain);
int TestQueued();
std::string TestLevels();
}  // namespace audio_out
namespace {
std::string g_orders_project, g_orders_report;
// "tour=<seconds>": every page of the rail shown in turn for that long, its name in the log first (a page that
// brings the app down is the last one named); screenshots are taken from outside meanwhile.
double g_tour_secs = 0, g_tour_next = 0;
size_t g_tour_at = 0;
void NextToolOrder() {
  if (g_orders_tools.empty()) return;
  const std::string line = g_orders_tools.front();
  g_orders_tools.erase(g_orders_tools.begin());
  const size_t eq = line.find('=');
  const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
  std::vector<std::wstring> parts;
  for (size_t at = 0; at <= v.size();) {
    size_t e = v.find(',', at);
    if (e == std::string::npos) e = v.size();
    parts.push_back(Wide(v.substr(at, e - at)));
    at = e + 1;
  }
  if (k == "run-tool") {
    const std::wstring script = parts[0];
    parts.erase(parts.begin());
    if (!RunTool(script, parts, [](int code) { Log("test: tool exit code " + std::to_string(code)); NextToolOrder(); }))
      Log("test: the tool did not start"), NextToolOrder();
  } else if (k == "shrink-movie" && parts.size() == 2) {
    std::thread([parts] {
      const std::string why = ShrinkMovie(parts[0], parts[1]);
      OnUiThread([why] { Log("test: shrink-movie " + (why.empty() ? std::string("ok") : "failed: " + why)); NextToolOrder(); });
    }).detach();
  } else if (k == "test-song" && parts.size() == 1) {
    // The song through the page's player with the output's own gain at 0: nothing is heard, and the log shows
    // that it was decoded (its level), that the device takes the samples (what is still waiting shrinks) and
    // that a jump works.
    audio_out::Load(parts[0]);
    std::thread([] {
      for (int i = 0; i < 600 && audio_out::State() == 0; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
      auto ui = [](std::function<void()> f) {
        std::atomic<bool> done{false};
        OnUiThread([&] { f(); done = true; });
        while (!done) std::this_thread::sleep_for(std::chrono::milliseconds(10));
      };
      int q0 = 0, q1 = 0, q2 = 0;
      bool playing = false;
      ui([&] {
        Log("test: song state " + std::to_string(audio_out::State()) + " " + audio_out::Error() + " length " + std::to_string(audio_out::Length()) + " s; " + audio_out::TestLevels());
        if (audio_out::State() != 1) return;
        audio_out::TestGain(0);
        audio_out::Play(0);
        q0 = audio_out::TestQueued();
        playing = audio_out::Playing();
      });
      std::this_thread::sleep_for(std::chrono::seconds(3));
      ui([&] { q1 = audio_out::TestQueued(); audio_out::Play(audio_out::Length() / 2); q2 = audio_out::TestQueued(); });
      std::this_thread::sleep_for(std::chrono::seconds(1));
      ui([&] {
        const int q3 = audio_out::TestQueued();
        audio_out::Pause();
        audio_out::TestGain(1);
        Log("test: song playing=" + std::to_string(playing) + " (gain 0), bytes waiting " + std::to_string(q0) + " -> " + std::to_string(q1) + " after 3 s; after a jump to the middle " +
            std::to_string(q2) + " -> " + std::to_string(q3) + " after 1 s");
        audio_out::Unload();
        NextToolOrder();
      });
    }).detach();
  } else if (k == "caw-import" && parts.size() == 2) {
    // <.cas>,<saves folder>: the launcher's own import into a saves folder of the test's choosing (the CAW page
    // imports into the game's saves, which a test leaves alone). The log gets the slot, never the name.
    wchar_t name[40] = L"", err[512] = L"";
    CawLogo* logos = nullptr;
    int n_logos = 0;
    const int slot = caw_import(parts[0].c_str(), parts[1].c_str(), name, 40, &logos, &n_logos, err, 512);
    if (logos) free(logos);
    Log(slot < 0 ? "test: caw-import failed: " + Utf8(err)
                 : "test: caw-import ok, slot " + std::to_string(slot + 1) + ", name of " + std::to_string(std::wcslen(name)) + " letters, " + std::to_string(n_logos) + " logo(s)");
    NextToolOrder();
  } else if (k == "make-bink" && parts.size() == 2) {  // <video or picture>,<out.bik>: wWinMain's --make-bink
    MakeBink(parts[0], parts[1], 0, 3, [](std::wstring out) { Log(out.empty() ? "test: bink failed" : "test: bink made"); NextToolOrder(); }, L"");
  } else
    NextToolOrder();
}
void StartOrders() {
  const fs::path file = fs::path(android::OwnFolder()) / "test_start.txt";
  Bytes d;
  if (!ReadFile(PathStr(file), d)) return;
  std::error_code ec;
  fs::remove(file, ec);
  std::wstring title_spec, title_save;
  const std::string s(d.begin(), d.end());
  for (size_t at = 0; at < s.size();) {
    size_t e = s.find('\n', at);
    if (e == std::string::npos) e = s.size();
    std::string line = s.substr(at, e - at);
    at = e + 1;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
    if (k == "page") g_orders_page = PageByName(Wide(v), g_page);
    else if (k == "title-test") title_spec = Wide(v);
    else if (k == "test-title-save") title_save = Wide(v);
    else if (k == "run-tool" || k == "shrink-movie" || k == "make-bink" || k == "test-song" || k == "caw-import") g_orders_tools.push_back(line);
    else if (k == "open") g_open_later = v;
    else if (k == "tour") g_tour_secs = std::max(0.5, std::atof(v.c_str()));
    else if (k == "report-game") session::TestReportGame(v);  // <package>: stands in for the game when a report is handed over
    else if (k == "test-report") g_orders_report = v;  // <what happened>: the report made into its folder, the game not started
    else if (k == "project-text") g_orders_project = v;  // a page's project keys as text (wWinMain's --test-roundtrip reads one so)
    else if (k == "test-lufs") {  // <song>,<report file>: the theme volume meter on one file (wWinMain's --test-lufs)
      const size_t comma = v.rfind(',');
      const std::string song = v.substr(0, comma), report = comma == std::string::npos ? std::string() : v.substr(comma + 1);
      std::thread([song, report] {
        double l = 0;
        std::string err;
        const bool ok = MeasureLufs(Wide(song), &l, &err);
        char b[160];
        std::snprintf(b, sizeof b, "%s %.2f LUFS %s", ok ? "ok" : "failed", l, err.c_str());
        Log(std::string("test: lufs ") + b);
        if (!report.empty()) WriteFile(report, Bytes(b, b + std::strlen(b)));
      }).detach();
    }
    Log("test: " + line);
  }
  if (!title_spec.empty()) title_page::TestStart(title_spec, title_save), g_page = PageId::kTitle, g_orders_page = true;
}

void Start() {
  session::InstallCrashHandler();
  {  // (std::filesystem's temp folder and the pages' own: inside the app's folder - there is no /tmp)
    const std::string tmp = android::OwnFolder() + "/tmp";
    std::error_code ec;
    fs::create_directories(tmp, ec);
    setenv("TMPDIR", tmp.c_str(), 1);
  }
  Log(std::string("SvR2011 Mod Maker ") + PORT_VERSION + " for Android, commit " + MM_COMMIT);
  LoadSettings();
  g_dev = d3d::Device();
  g_ctx = d3d::Context();
  g_scale = android::UiScaleUsed();
  ImGui::GetStyle() = ImGuiStyle();  // (the shell scaled its own style already: the pages' look starts from the plain one, as on Windows)
  Style();
  {  // (the pages' look at the phone's scale, with what a thumb needs: shell.cpp StyleForTouch)
    ImGuiStyle& s = ImGui::GetStyle();
    s.ScaleAllSizes(g_scale);
    s.TouchExtraPadding = ImVec2(4 * g_scale, 4 * g_scale);
    s.ScrollbarSize = 22 * g_scale;
    s.GrabMinSize = 22 * g_scale;
  }
  FindGame();
  if (g_game.empty()) Status("No game folder yet: install the game with its own app first, or pick its folder at the top right.");
  blender_link::Init();
  weapon_page::LinkInit();
  star_page::LinkInit();
  arena_page::LinkInit();
  // (the converters' tools are unpacked on a worker at the first start after an install; the tools check, which
  // looks for them, comes when they are in place)
  android::SetUpTools([](const std::string& line) { Status(line); },
                      [](const std::string& error) {
                        OnUiThread([error] {
                          if (!error.empty()) Log("tools: " + error), Status("The converters are not ready: " + error);
                          RecheckTools();
                          StartupToolsCheck();
                          Log(ToolVersions());
                          NextToolOrder();
                          if (error.empty() && ProgressNow().empty()) Status(g_game.empty() ? "Ready. No game folder yet." : "Ready. Game folder: " + Utf8(g_game));
                        });
                      });
  editor::Hooks hooks;
  hooks.log = [](const std::string& s) { Log(s); };
  hooks.test_in_game = [] { arena_page::TestInGame(); };
  hooks.pick_picture = [](const char* title) { return Utf8(PickFile(false, Wide(title).c_str(), kPictureFilter, 1)); };
  if (!g_game.empty())
    for (int i = 0; i < 20; ++i) hooks.library.push_back({g_arenas[i].name, ArenaPath(i)});
  hooks.library_mods = [] {
    std::vector<std::pair<std::string, std::string>> out;
    std::error_code ec;
    if (g_game.empty()) return out;
    for (const auto& e : fs::directory_iterator(fs::path(g_game) / L"Mods" / L"Arenas", ec)) {
      const fs::path pac = e.path() / L"arena.pac";
      std::error_code no;
      if (!fs::is_regular_file(pac, no)) continue;
      Bytes man;
      std::string name;
      if (svrfmt::ReadFile(PathStr(e.path() / L"manifest.txt"), man)) name = Value(std::string(man.begin(), man.end()), "name");
      out.push_back({name.empty() ? Utf8(e.path().filename().wstring()) : name, PathStr(pac)});
    }
    std::sort(out.begin(), out.end());
    return out;
  };
  hooks.discs = [] {
    std::vector<std::pair<std::string, std::string>> out;
    if (DiscsReady())
      for (const auto& d : Discs()) out.push_back({d.game + "  (" + Utf8(std::filesystem::path(d.path).filename().wstring()) + ")", Utf8(d.path)});
    return out;
  };
  hooks.pick_disc = [] {
    static const COMDLG_FILTERSPEC kDisc[1] = {{L"Disc images (*.iso)", L"*.iso"}};
    return Utf8(PickFile(false, L"A game disc whose arena lights to read", kDisc, 1));
  };
  hooks.pick_game_folder = [] { return Utf8(PickFolder(L"WWE 2K24's game folder (the one with its .exe)", OtherGameStart("newer2k"))); };
  hooks.light_looks = [](const std::string& path, std::function<void(bool, const std::string&)> done) {
    return RunToolJson(L"light_looks.py", {Wide(path), L"--text"}, [done](int code, const std::string& out) { done(code == 0, out); });
  };
  editor::Init(g_dev, g_ctx, hooks);
  char_preview::Init(g_dev, g_ctx);
  ProjectReset();
  StartOrders();
  if (!g_orders_page)
    g_page = PageId::kInstalled;  // (what a phone is for first: the mods that are installed, checking and installing one)
  g_started_pages = true;
}

// Without "All files access" the game's folder can't be read: said in plain words, with the way to allow it. The
// app opens all the same when the user goes on without.
bool AccessScreen() {
  if (android::StorageAllowed() || g_open_anyway) return false;
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(vp->Pos);
  ImGui::SetNextWindowSize(vp->Size);
  ImGui::Begin("##access", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
  ImGui::Dummy(ImVec2(0, 24 * g_scale));
  ImGui::PushTextWrapPos(0);
  ImGui::TextUnformatted("SvR2011 Mod Maker");
  ImGui::Spacing();
  ImGui::TextUnformatted("The game and its mods are in the phone's shared storage (games/WWE SmackDown vs. Raw 2011). To read and "
                         "change them, the Mod Maker needs Android's \"All files access\", the same permission the game's own app has.");
  ImGui::PopTextWrapPos();
  ImGui::Spacing();
  PushAccent();
  if (ImGui::Button("Allow file access...", ImVec2(260 * g_scale, 0))) android::AskStorage();
  PopAccent();
  ImGui::SameLine();
  if (ImGui::Button("Open without it", ImVec2(220 * g_scale, 0))) g_open_anyway = true;
  ImGui::TextDisabled("Without it the Mod Maker opens, but finds no game and can't install anything.");
  ImGui::End();
  return true;
}

// The hints a phone needs over the pages: the game may be running; little memory is free.
void Hints() {
  const bool game = android::GameMayBeRunning();
  static int mem = 0, mem_age = 0;
  if (--mem_age <= 0) mem = android::FreeMemoryMb(), mem_age = 300;
  const bool low = mem > 0 && mem < 900;
  if (!game && !low) return;
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x / 2, vp->Pos.y + vp->Size.y - 34 * g_scale), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
  ImGui::SetNextWindowBgAlpha(0.95f);
  ImGui::Begin("##hints", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                                    ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
  if (game) {
    ImGui::TextUnformatted("The game may be running. Close it before you install or remove a mod.");
    ImGui::SameLine();
    if (ImGui::SmallButton("I closed the game")) android::GameClosedByUser();
  }
  if (low) ImGui::Text("Little memory is free (%d MB): close the game and other apps first.", mem);
  ImGui::End();
}

void Frame() {
  if (AccessScreen()) return;
  if (!g_started_pages) return;
  if (g_game.empty() && --g_game_look <= 0) {  // (file access just allowed, or the game installed meanwhile)
    g_game_look = 120;
    FindGame();
  }
  if (!g_open_later.empty() && !Busy()) ProjectOpen(Wide(std::exchange(g_open_later, std::string())));
  if (g_tour_secs > 0 && ImGui::GetTime() >= g_tour_next) {
    if (g_tour_at < std::size(kPages)) {
      g_page = kPages[g_tour_at].id;
      Log("tour: page " + std::to_string(g_tour_at + 1) + " of " + std::to_string(std::size(kPages)) + ": " + kPages[g_tour_at].name);
      ++g_tour_at;
      g_tour_next = ImGui::GetTime() + g_tour_secs;
    } else {
      Log("tour: done");
      g_tour_secs = 0;
    }
  }
  if (!g_orders_report.empty() && !Busy() && ImGui::GetFrameCount() > 30) session::TestReport(std::exchange(g_orders_report, std::string()));
  if (!g_orders_project.empty() && !Busy()) {
    const std::string file = std::exchange(g_orders_project, std::string());
    Bytes t;
    ProjectIn in;
    if (ReadFile(file, t)) in.files.push_back({"project.txt", t});
    Log(std::string("test: project-text ") + (!in.files.empty() && ProjectOpenIn(in, false, Wide(file)) ? "opened" : "not opened"));
  }
  Draw();
  Hints();
  session::PresentResult(0);
  d3d::EndFrame();   // (the 3D views' targets off: ImGui draws to the screen)
  FlushReleases();   // (pictures let go of while this frame was built; the frame's own draw list is the shell's next step)
}

bool MayClose() {
  if (ProjectDirty() && !g_quit_asked) {
    const int r = android::Ask("SvR2011 Mod Maker", "Save the project before closing?", {"Save", "Don't save", "Cancel"});
    if (r == 2) return false;
    if (r == 0 && !ProjectSave(false)) return false;
  } else if (!g_quit_asked) {  // (Back is pressed by mistake on a phone: asked once)
    if (android::Ask("SvR2011 Mod Maker", "Leave the Mod Maker?", {"Leave", "Stay"}) != 0) return false;
  }
  SaveSettings();
  return true;
}

}  // namespace

int main(int, char**) {
  mm::android::Hooks hooks;
  hooks.start = Start;
  hooks.frame = Frame;
  hooks.message = [](unsigned msg, uintptr_t, intptr_t) {
    if (msg == WM_CLOSE) g_quit_asked = true, mm::android::Quit();  // (the pages' own "close now")
  };
  hooks.open_file = [](const std::string& path) { g_open_later = path; };
  hooks.may_close = MayClose;
  const int code = mm::android::Run(hooks);
  if (g_worker.joinable()) g_worker.join();
  blender_link::Shutdown();
  return code;
}
