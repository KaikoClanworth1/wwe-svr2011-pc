// "Rooms from your discs" (Arena group): the backstage rooms of Here Comes the Pain and Shut Your Mouth, made from a mod
// maker's own PS2 discs into one mod, Mods\Backstage\backstage_classics, and saved as a .svrmod: only the maker needs the discs. The full mod
// needs both; Here Comes the Pain's alone makes its rooms for the maker's own game.
// The work is tools/backstage_discs.py's `check` (a picked disc) and `make` (HCTP's and SYM's converters behind one
// command: docs/BACKSTAGE_DISCS.md); it builds the whole mod beside the old one, and this page puts it in
// place; `save` writes the .svrmod. Nothing of either game comes with the Mod Maker.
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "app.h"
#include "disc_list.h"
#include "json.h"
#include "mod_check.h"
#include "tool_run.h"
#include "../src/backstage_rows.h"
#include "../src/no_mods.h"

namespace fs = std::filesystem;

namespace mm {
namespace backstage_discs {
namespace {

struct Source {
  const char* key;   // disc_list's
  const char* arg;   // the command's
  const char* name;
  const char* what;
  int from, to;      // its room numbers (hctp=): which game a row in the installed mod is of
};
const Source kSources[] = {
    {"ps2_hctp", "hctp", "Here Comes the Pain", "Parking lot, training room, Times Square and more, with doors between them.", 30, 39},
    {"ps2_sym", "sym", "Shut Your Mouth", "The arena's backstage, the city and more, with doors between them.", 100, 199},
};
constexpr int kCount = 2;

const char kGood[] = "Installed. Turn it on in the launcher's Mods tab.";
bool g_running = false;
std::map<std::string, Json> g_checked;  // `check`'s answer for a disc, by its path
std::string g_error, g_done, g_notes;  // (g_notes: what `make` warned of)
bool g_test_go = false;

std::wstring Script() {
  const char* t = std::getenv("SVR2011_TEST_BACKSTAGE_DISCS");  // (tests: tools\dev\backstage_discs_standin.py)
  return t && *t ? Wide(t) : L"backstage_discs.py";
}
fs::path ModDir() { return fs::path(g_game) / L"Mods" / L"Backstage" / L"backstage_classics"; }
fs::path NewDir() { return fs::path(g_game) / L"Mods" / L".new-Backstage-backstage_classics"; }
fs::path OldDir() { return fs::path(g_game) / L"Mods" / L".old-Backstage-backstage_classics"; }
fs::path WorkDir() { return fs::path(g_game) / L"Mods" / L".convert" / L"backstage_discs"; }

// Which games' rooms the installed mod has (bit 0 HCTP, bit 1 SYM). Read again every second, and at once after a run.
double g_made_at = -10;
int Made() {
  static int made = 0;
  if (ImGui::GetTime() - g_made_at < 1) return made;
  g_made_at = ImGui::GetTime();
  made = 0;
  std::vector<std::string> rows;
  if (!svr2011::BackstageRowNames(ModDir(), &rows)) return made;
  for (const auto& r : rows) {
    std::ifstream in(ModDir() / "rows" / r / "manifest.txt", std::ios::binary);
    int room = 0;
    for (std::string l; std::getline(in, l);)
      if (l.rfind("hctp=", 0) == 0) room = std::atoi(l.c_str() + 5);
    for (int i = 0; i < kCount; ++i)
      if (room >= kSources[i].from && room <= kSources[i].to) made |= 1 << i;
  }
  return made;
}

const Json& Checked(int i) {
  static const Json kNone;
  const auto it = g_checked.find(Utf8(disc_list::PathFor(kSources[i].key)));
  return it == g_checked.end() ? kNone : it->second;
}
// Asks the converter about a newly picked disc (one at a time).
void Check() {
  for (int i = 0; i < kCount && !Busy(); ++i) {
    const std::wstring path = disc_list::PathFor(kSources[i].key);
    if (path.empty() || g_checked.count(Utf8(path))) continue;
    g_checked[Utf8(path)] = Json();
    RunToolJson(Script(), {L"check", L"--src", path, L"--game", g_game}, [path](int code, const std::string& out) {
      Json j;
      if (!ParseJson(out, j) || j.type != Json::Type::kObject || (!j["ok"].Truthy() && j["error"].Str().empty())) {
        Log("rooms from discs: check gave no answer (exit " + std::to_string(code) + ")");
        ParseJson("{\"ok\": false, \"error\": \"This disc can't be read. The log below says more.\"}", j);
      }
      g_checked[Utf8(path)] = std::move(j);
    });
  }
}
bool Checking(int i) { return !disc_list::PathFor(kSources[i].key).empty() && Checked(i).IsNull(); }
// "" when the disc set for it can be used, else why not.
std::string DiscProblem(int i) {
  const Json& c = Checked(i);
  if (c.IsNull()) return {};
  if (!c["ok"].Truthy()) return c["error"].Str();
  if (c["game"].Str() != kSources[i].arg) return std::string("That isn't a ") + kSources[i].name + " disc.";
  return {};
}
bool Ready(int i) { return !Checked(i).IsNull() && !disc_list::PathFor(kSources[i].key).empty() && DiscProblem(i).empty(); }

// The discs a press of the button makes, 0 none. Shut Your Mouth's rooms take the weapons and the cart from Here Comes the Pain's (Main, 25 Dec),
// so its disc is always needed; and the whole mod is made anew each time, so nothing that is there may be left out.
int ToMake() {
  if (!Ready(0)) return 0;
  const int make = 1 | Ready(1) << 1;
  return Made() & ~make ? 0 : make;
}

double NeedMb(int make) {
  // (each game's converted rooms stay in the work folder until the whole mod is written beside them: twice their size;
  // the converter's other work files are gone or done with when the next one starts)
  double most = 0, stay = 0;
  for (int i = 0; i < kCount; ++i)
    if (make >> i & 1) most = std::max(most, Checked(i)["work_mb"].n), stay += 2 * Checked(i)["mod_mb"].n;
  return most + stay;
}
double FreeMb() {
  if (const char* t = std::getenv("SVR2011_TEST_FREE_MB"); t && *t) return std::atof(t);
  std::error_code ec;
  const auto s = fs::space(fs::path(g_game), ec);
  return ec ? -1 : double(s.available) / (1 << 20);
}
std::string Size(double mb) {
  char t[32];
  if (mb >= 1000) std::snprintf(t, sizeof t, "%.1f GB", mb / 1024);
  else std::snprintf(t, sizeof t, "%.0f MB", mb);
  return t;
}

// The finished mod into its place: on or off as it was, a new one off. "" or why not (the old one is as it was then).
std::string Install() {
  std::error_code ec;
  std::vector<std::string> rows, left_out;
  if (!svr2011::BackstageRowNames(NewDir(), &rows) || rows.empty() || svr2011::BackstageRowsOf(NewDir(), &left_out).size() != rows.size())
    return "The rooms came out incomplete, so they weren't installed. The log below says more.";
  const bool had = fs::exists(ModDir() / "manifest.txt", ec);
  if (!had || fs::exists(ModDir() / "disabled", ec)) std::ofstream(NewDir() / "disabled").flush();
  fs::remove_all(OldDir(), ec);
  fs::create_directories(ModDir().parent_path(), ec);
  if (fs::exists(ModDir(), ec)) {
    fs::rename(ModDir(), OldDir(), ec);
    if (ec) return "The old rooms are in use. Close the game, then try again.";
  }
  fs::rename(NewDir(), ModDir(), ec);
  if (ec) {
    Log("rooms from discs: " + ec.message());
    std::error_code back;
    fs::rename(OldDir(), ModDir(), back);
    return "The rooms couldn't be put into the game folder. Close the game, then try again.";
  }
  fs::remove_all(OldDir(), ec);
  return {};
}

void Make(int which) {
  std::error_code ec;
  if (fs::exists(OldDir(), ec) && !fs::exists(ModDir(), ec)) fs::rename(OldDir(), ModDir(), ec);  // (stopped between the two renames)
  fs::remove_all(NewDir(), ec);
  std::vector<std::wstring> args = {L"make"};
  for (int i = 0; i < kCount; ++i)
    if (which >> i & 1) args.push_back(Wide(std::string("--") + kSources[i].arg)), args.push_back(disc_list::PathFor(kSources[i].key));
  for (const std::wstring& a : {std::wstring(L"--game"), g_game, std::wstring(L"--out"), NewDir().wstring(), std::wstring(L"--work"), WorkDir().wstring()})
    args.push_back(a);
  // (Main, 29 Dec: which Python, numpy and Pillow made the rooms goes into the log only - nothing in the mod, so the
  // rooms' online value stays free of it; made_with= is the packer's fixed line)
  if (const std::string v = ToolVersions(); !v.empty()) Log("rooms from your discs: made with " + v);
  g_error.clear(), g_done.clear(), g_notes.clear();
  g_running = RunToolJson(Script(), args, [](int code, const std::string& out) {
    g_running = false, g_made_at = -10;
    Json j;
    const bool read = ParseJson(out, j) && j.type == Json::Type::kObject;
    for (const auto& w : j["warnings"].items) Log("rooms from discs: " + w.Str()), g_notes += (g_notes.empty() ? "" : "\n") + w.Str();
    if (ToolCancelled()) g_error = "Stopped. Your game wasn't changed. Press the button again to go on from there.";
    else if (read && code == 0 && j["ok"].Truthy()) g_error = Install();
    else if (read && !j["error"].Str().empty()) g_error = j["error"].Str();
    else g_error = "The rooms couldn't be made. The log below says more. Nothing was changed.";
    std::error_code ec;
    if (!g_error.empty()) return void(fs::remove_all(NewDir(), ec));
    g_done = fs::exists(ModDir() / "disabled", ec) ? kGood : "Installed. They're in the game the next time you start it.";
    Status(g_done);
  });
  if (!g_running) g_error = "It couldn't start. The log below says why.";
}

// ---- a finished mod as a .svrmod ----

struct SaveBox {
  char name[61] = "", author[41] = "", version[21] = "1.0";
  std::string good, bad;
};
SaveBox g_save;
bool g_save_read = false, g_saving = false;

SaveBox& Box() {
  if (!g_save_read) {
    g_save_read = true;
    std::ifstream in(ModDir() / "manifest.txt", std::ios::binary);
    for (std::string l; std::getline(in, l);) {
      while (!l.empty() && l.back() == '\r') l.pop_back();
      if (l.rfind("name=", 0) == 0) std::snprintf(g_save.name, sizeof g_save.name, "%s", l.c_str() + 5);
      if (l.rfind("author=", 0) == 0) std::snprintf(g_save.author, sizeof g_save.author, "%s", l.c_str() + 7);
      if (l.rfind("version=", 0) == 0) std::snprintf(g_save.version, sizeof g_save.version, "%s", l.c_str() + 8);
    }
  }
  return g_save;
}

void SaveTo(const std::wstring& file) {
  SaveBox& b = Box();
  b.good.clear(), b.bad.clear();
  g_saving = true;
  const bool started = RunToolJson(
      Script(),
      {L"save", L"--mod", ModDir().wstring(), L"--out", file, L"--name=" + Wide(b.name), L"--author=" + Wide(b.author), L"--version=" + Wide(b.version)},
      [file](int code, const std::string& out) {
        Json j;
        const bool read = ParseJson(out, j) && j.type == Json::Type::kObject;
        std::string bad;
        if (ToolCancelled()) bad = "Stopped. Nothing was saved.";
        else if (!read || code || !j["ok"].Truthy()) bad = read && !j["error"].Str().empty() ? j["error"].Str() : "The file couldn't be saved. The log below says more.";
        if (!bad.empty()) {
          std::error_code ec;
          fs::remove(fs::path(file + L".part"), ec);
          g_saving = false, g_save.bad = bad;
          return;
        }
        const double mb = j["bytes"].n / (1 << 20);
        WhenIdle([file, mb] { RunInBackground([file, mb] {  // (the check every .svrmod can get on the Installed mods page)
          std::string wrong;
          for (const Problem& x : CheckSvrmod(file)) {
            Log(std::string(x.error ? "  must fix: " : "  check: ") + x.text);
            if (x.error && wrong.empty()) wrong = x.text;
          }
          OnUiThread([file, mb, wrong] {
            SaveBox& b = g_save;
            g_saving = false;
            if (!wrong.empty()) return void(b.bad = "Saved, but the check found something wrong, so don't share it: " + wrong);
            b.good = "Saved and checked: " + FileName(file) + ", " + Size(mb) + ".";
            Status(b.good);
          });
        }); });
      });
  if (!started) g_saving = false, b.bad = "It couldn't start. The log below says why.";
}

void ShareSection(float w) {
  if (!Made()) return;
  ImGui::Spacing();
  ImGui::SeparatorText("Share your rooms");
  if (Made() != 3) {  // (one game's alone would pass for the whole mod: same id, half the rooms)
    ImGui::TextDisabled("These are only Here Comes the Pain's rooms, for your own game. To save the full mod as a .svrmod, add your Shut Your Mouth disc.");
    return;
  }
  ImGui::TextDisabled("Save them as a .svrmod file. Players add it in the launcher's Mods tab. They don't need the discs.");
  SaveBox& b = Box();
  ImGui::BeginDisabled(Busy() || g_saving);
  const float gap = ImGui::GetStyle().ItemSpacing.x;
  ImGui::SetNextItemWidth(w * 0.45f - gap);
  ImGui::InputTextWithHint("##name", "Name", b.name, sizeof b.name);
  ImGui::SameLine();
  ImGui::SetNextItemWidth(w * 0.35f - gap);
  ImGui::InputTextWithHint("##author", "Your name (optional)", b.author, sizeof b.author);
  ImGui::SameLine();
  ImGui::SetNextItemWidth(w * 0.2f);
  ImGui::InputTextWithHint("##version", "Version", b.version, sizeof b.version);
  if (ImGui::Button("Save as .svrmod...")) {
    const std::wstring f = PickFile(true, L"Save the rooms", kModFilter, 1, L"svrmod", L"backstage_classics.svrmod");
    if (!f.empty()) SaveTo(f);
  }
  ImGui::EndDisabled();
  if (g_saving) {
    const std::string at = ProgressNow();  // ("<n>%  <text>")
    const size_t sp = at.find("%  ");
    ImGui::SameLine();
    ImGui::TextDisabled("%s", sp == std::string::npos ? "Checking the file ..." : (at.substr(sp + 3) + " ... " + at.substr(0, sp + 1)).c_str());
  }
  if (!b.good.empty()) ImGui::TextColored(ImVec4(0.55f, 0.85f, 0.55f, 1), "%s", b.good.c_str());
  if (!b.bad.empty()) ImGui::TextColored(kBad, "%s", b.bad.c_str());
}

void DiscCard(int i, float w, float h) {
  const Source& s = kSources[i];
  const std::wstring path = disc_list::PathFor(s.key);
  const std::string bad = path.empty() ? "" : DiscProblem(i);
  ImGui::PushID(s.key);
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyleColorVec4(ImGuiCol_FrameBg));
  ImGui::BeginChild("disc", ImVec2(w, h), ImGuiChildFlags_Borders);
  ImGui::SetWindowFontScale(1.25f);
  ImGui::TextUnformatted(s.name);
  ImGui::SetWindowFontScale(1.0f);
  ImGui::PushTextWrapPos(0);
  ImGui::TextDisabled("%s", s.what);
  ImGui::Spacing();
  const ImVec4 green(0.55f, 0.85f, 0.55f, 1);
  const bool made = Made() >> i & 1;
  if (path.empty()) {
    if (!made) ImGui::TextUnformatted("No disc picked.");
  }
  else if (Checking(i)) ImGui::TextDisabled("Looking at your disc ...");
  else if (!bad.empty()) ImGui::TextColored(kBad, "%s", bad.c_str());
  else ImGui::TextColored(green, "Your disc: %s", FileName(path).c_str());
  if (path.size() && bad.empty())
    for (const auto& w : Checked(i)["warnings"].items) ImGui::TextColored(kWarn, "%s", w.Str().c_str());
  if (i == 1 && path.size() && bad.empty() && !Checking(i) && !Ready(0))
    ImGui::TextColored(kWarn, "Pick your Here Comes the Pain disc too: these rooms need its weapons and its cart.");
  if (made) ImGui::TextColored(green, "Its rooms are in your game.");
  ImGui::PopTextWrapPos();
  ImGui::SetCursorPosY(h - ImGui::GetFrameHeight() - ImGui::GetStyle().WindowPadding.y);
  ImGui::BeginDisabled(g_running);
  const bool good = path.empty() ? made : bad.empty();
  if (!good) PushAccent();
  else ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonHovered));
  if (ImGui::Button(path.empty() ? "Pick your disc (.iso)..." : "Change it...")) disc_list::PickFor(s.key, false), g_error.clear(), g_done.clear();
  if (!good) PopAccent();
  else ImGui::PopStyleColor();
  ImGui::SameLine();
  if (ImGui::SmallButton("or a folder...")) disc_list::PickFor(s.key, true), g_error.clear(), g_done.clear();
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("The disc's files, copied into a folder.");
  ImGui::EndDisabled();
  ImGui::EndChild();
  ImGui::PopStyleColor();
  ImGui::PopID();
}

// What Setup can install and the converters need, all at once; "" when it is all there.
std::string MissingTools() {
  std::string m = PythonMissing();
  m = m.substr(0, m.find(" ("));  // (without its hint where to go)
  if (const char* t = std::getenv("SVR2011_TEST_NO_FFMPEG"); FfmpegExe().empty() || (t && *t)) m += m.empty() ? "ffmpeg" : ", ffmpeg";
  return m;
}

}  // namespace

void Draw() {
  Heading("Rooms from your discs", "Turn the backstage rooms of two older SmackDown! games into one mod, from your own PlayStation 2 discs. Only you "
                                   "need the discs: everybody else just installs the .svrmod you save here.");
  const std::string missing = MissingTools();
  if (!missing.empty()) {
    ImGui::TextColored(kWarn, "This needs free tools that aren't installed yet: %s.", missing.c_str());
    if (ImGui::Button("Install what's missing...")) OpenToolsPanel();
    ImGui::SameLine();
    if (ImGui::SmallButton("Check again")) RecheckTools();
    return;
  }
  std::error_code ec;
  if (ToolsDir().empty() || !fs::exists(fs::path(ToolsDir()) / Script(), ec)) {
    ImGui::TextDisabled("This isn't in this version of the Mod Maker yet.");
    return;
  }
  if (SvrmodExe().empty() || VgmstreamExe().empty()) {  // (they come with the Mod Maker: Setup can't get them)
    ImGui::TextColored(kBad, "The Mod Maker isn't complete: %s missing. Unpack the Mod Maker again.",
                       SvrmodExe().empty() && VgmstreamExe().empty() ? "svrmod.exe and vgmstream are" : SvrmodExe().empty() ? "svrmod.exe is" : "vgmstream is");
    return;
  }
  if (!g_running) Check();
  const float gap = 12 * g_scale, w = std::min(430 * g_scale, (ImGui::GetContentRegionAvail().x - gap) / 2), h = 250 * g_scale;
  for (int i = 0; i < kCount; ++i) {
    if (i) ImGui::SameLine(0, gap);
    DiscCard(i, w, h);
  }
  ImGui::PushTextWrapPos(2 * w + gap);
  if (const std::string note = disc_list::Note(); !note.empty()) ImGui::TextColored(kWarn, "%s", note.c_str());
  ImGui::Spacing();
  const int make = ToMake();
  const double need = NeedMb(make), free = FreeMb();
  const bool checking = Checking(0) || Checking(1), room = free < 0 || free >= need;
  if (g_running) {
    const std::string p = ProgressNow();  // ("<n>%  <text>")
    const size_t sp = p.find("%  ");
    const int pct = std::clamp(std::atoi(p.c_str()), 0, 100);
    ImGui::ProgressBar(float(pct) / 100, ImVec2(2 * w + gap, 0), sp == std::string::npos ? "Starting" : p.substr(0, sp + 1).c_str());
    ImGui::TextUnformatted(sp == std::string::npos ? "Starting ..." : p.substr(sp + 3).c_str());
    if (ImGui::Button("Stop")) CancelTool();
    ImGui::SameLine();
    ImGui::TextDisabled("You can stop at any time: your game isn't changed until it's done, and it goes on from there next time.");
    ImGui::PopTextWrapPos();
    return;
  }
  const char* label = Made() && make && !(make & ~Made()) ? "Make the rooms again" : Made() && make ? "Add the new rooms" : "Make the rooms";
  ImGui::BeginDisabled(!make || checking || !room || Busy());
  const bool again = make && !(make & ~Made());  // (all there already: no main action)
  if (!again) PushAccent();
  const bool press = ImGui::Button(label, ImVec2(260 * g_scale, 40 * g_scale));
  if (!again) PopAccent();
  ImGui::EndDisabled();
  if (checking) ImGui::TextDisabled("One moment ...");
  else if (!Ready(0)) ImGui::TextDisabled("Pick your Here Comes the Pain disc first. The full mod needs both discs.");
  else if (!make) ImGui::TextDisabled("Pick your Shut Your Mouth disc too: the rooms are all made again, and its rooms would be lost.");
  else if (!room)
    ImGui::TextColored(kBad, "Not enough free space on drive %s it needs %s, and %s is free. Make some space, then come back.",
                       Utf8(fs::path(g_game).root_name().wstring()).c_str(), Size(need).c_str(), Size(free).c_str());
  else if (need > 0) {
    int minutes = 0;  // (of all that will be made: with one of them unknown, none is said)
    bool known = true;
    for (int i = 0; i < kCount; ++i)
      if (make >> i & 1) known &= Checked(i)["minutes"].Int() > 0, minutes += Checked(i)["minutes"].Int();
    std::string t = "It needs " + Size(need) + " of free space while it works. " + Size(free) + " is free.";
    if (known && minutes > 0) t += " It takes about " + std::to_string(minutes) + " minutes.";
    t += " You can stop it at any time.";
    if (make != 3) t += " With this disc alone you get only its own rooms, for yourself. The full mod needs both discs.";
    ImGui::TextDisabled("%s", t.c_str());
  }
  if (!g_done.empty()) {
    ImGui::Spacing();
    ImGui::TextColored(ImVec4(0.55f, 0.85f, 0.55f, 1), "%s", g_done.c_str());
    if (!g_notes.empty()) ImGui::TextColored(kWarn, "%s", g_notes.c_str());
    if (svr2011::BackstageModsOff()) ImGui::TextColored(kWarn, "Backstage mods are still switched off in this version of the game.");
  }
  if (!g_error.empty()) {
    ImGui::Spacing();
    ImGui::TextColored(kBad, "%s", g_error.c_str());
  }
  ShareSection(2 * w + gap);
  if (const char* t = std::getenv("SVR2011_TEST_SAVE_ROOMS"); t && *t && !Busy() && !g_saving && Made() == 3 && !g_test_go) {  // (tests: saved to this file, once)
    static bool once = false;
    if (!once) once = true, SaveTo(Wide(t));
  }
  ImGui::PopTextWrapPos();
  if ((press || g_test_go) && make && !checking && room && !Busy()) g_test_go = false, Make(make);
}

// Test aid --rooms-test <hctp disc|->,<sym disc|->[,go]: the discs set by hand (their ids taken as right), and the button pressed.
void TestStart(const std::string& spec) {
  size_t at = 0;
  for (int i = 0; i < 3; ++i) {
    const size_t c = std::min(spec.find(',', at), spec.size());
    const std::string v = spec.substr(at, c - at);
    if (i < kCount && !v.empty() && v != "-") disc_list::Set(kSources[i].key, Wide(v), disc_list::GameByKey(kSources[i].key)->ids[0]);
    if (i == kCount) g_test_go = v == "go";
    if (c >= spec.size()) break;
    at = c + 1;
  }
}

}  // namespace backstage_discs
}  // namespace mm
