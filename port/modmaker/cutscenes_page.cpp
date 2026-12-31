// Cutscenes page (the game: src/cutscene_mods.cpp; docs/CUTSCENE_PORTING.md): Story Designer scenes from the player's
// other WWE games (tools/cutscene_port.py: WWE '13, 2K14, 2K15), watched in the Full preview and put into one mod:
// manifest.txt (type=cutscene), scenes.txt and scenes\*.evp / *.evt. It installs into <game>\Mods\Cutscenes\<id>; in the
// game each scene is in its own section of Story Designer's list, its game's name in front.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <set>

#include "app.h"
#include "disc_list.h"
#include "full_preview.h"
#include "json.h"
#include "mod_check.h"
#include "svrfmt/zip_write.h"
#include "tool_run.h"

namespace mm {
namespace cutscenes_page {

using namespace svrfmt;

namespace {

const char* const kGames[] = {"wwe13", "wwe2k14", "wwe2k15"};  // (cutscene_port.py's; disc_list's keys)

struct Scene {
  std::vector<std::string> f;  // its scenes.txt line: scene, key, number, evp, evt, category, people, flags, name, text
  Bytes evp, evt;
  const std::string& Key() const { return f[1]; }
  const std::string& Name() const { return f[8]; }
  int People() const { return int(std::count(f[6].begin(), f[6].end(), ',')) + 1; }
};
struct Mod {
  char name[64] = "", author[64] = "", version[16] = "1.0";
  std::vector<Scene> scenes;
};
Mod g_m;
int g_game_pick = 0;
std::string g_list_for, g_list_error;
std::vector<Json> g_list;
std::set<std::string> g_ticked;  // keys
char g_find[64] = "";
std::string g_note;  // what the last convert said
std::wstring g_test_spec, g_test_save;
int g_test_step = 0;

std::string GameName(const std::string& key) {
  const std::string g = key.substr(0, key.find('/'));
  return g == "wwe13" ? "WWE '13" : g == "wwe2k14" ? "WWE 2K14" : g == "wwe2k15" ? "WWE 2K15" : g;
}
// The scene's number in its own game: the three games share their scenes under the same numbers.
std::string SceneNumber(const std::string& key) { return key.substr(key.find('/') + 1); }

const Scene* InMod(const std::string& key) {
  for (const Scene& s : g_m.scenes)
    if (s.Key() == key) return &s;
  return nullptr;
}
// The same scene from another of these games, already in the mod.
const Scene* SameInMod(const std::string& key) {
  if (key.find('/') == std::string::npos) return nullptr;
  for (const Scene& s : g_m.scenes)
    if (s.Key() != key && SceneNumber(s.Key()) == SceneNumber(key) && s.Key().find('/') != std::string::npos) return &s;
  return nullptr;
}

std::string ModId() { return IdFrom(g_m.name, "cutscenes"); }
fs::path Work() { return fs::path(g_game) / L"Mods" / L".convert" / L"cutscenes"; }

std::vector<std::string> Tabs(const std::string& l) {
  std::vector<std::string> out(1);
  for (char c : l)
    if (c == '\t') out.emplace_back();
    else out.back() += c;
  return out;
}

// The scenes of a scenes.txt, their files from `read`.
std::vector<Scene> ReadScenes(const std::string& text, const std::function<bool(const std::string&, Bytes&)>& read) {
  std::vector<Scene> out;
  for (size_t at = 0; at < text.size();) {
    size_t e = text.find('\n', at);
    if (e == std::string::npos) e = text.size();
    std::string l = text.substr(at, e - at);
    at = e + 1;
    while (!l.empty() && l.back() == '\r') l.pop_back();
    Scene s;
    s.f = Tabs(l);
    if (s.f.size() != 10 || s.f[0] != "scene" || s.f[1].empty()) continue;
    if (read(s.f[3], s.evp) && read(s.f[4], s.evt) && s.evp.size() > 0x50 && s.evt.size() > 0x120) out.push_back(std::move(s));
  }
  return out;
}
std::vector<Scene> ReadFolder(const fs::path& dir) {
  Bytes t;
  if (!ReadFile(PathStr(dir / L"scenes.txt"), t)) return {};
  return ReadScenes(std::string(t.begin(), t.end()), [&](const std::string& f, Bytes& b) { return ReadFile(PathStr(dir / fs::u8path(f)), b); });
}

void Add(Scene s) {
  for (Scene& x : g_m.scenes)
    if (x.Key() == s.Key()) {
      x = std::move(s);
      Touch();
      return;
    }
  g_m.scenes.push_back(std::move(s));
  std::stable_sort(g_m.scenes.begin(), g_m.scenes.end(), [](const Scene& a, const Scene& b) { return a.Name() < b.Name(); });
  Touch();
}

void Watch(const Scene& s) {
  const fs::path dir = Work() / L"watch";
  std::error_code ec;
  fs::create_directories(dir, ec);
  full_preview::Request r;
  r.scene_evp = (dir / L"scene.evp").wstring(), r.scene_evt = (dir / L"scene.evt").wstring();
  if (!WriteFile(Utf8(r.scene_evp), s.evp) || !WriteFile(Utf8(r.scene_evt), s.evt)) {
    Status("The scene couldn't be written for the preview.");
    return;
  }
  r.star = 139;
  r.model = (fs::path(g_game) / L"pac" / L"ch" / L"ch139.pac").wstring();  // (one body for everyone in it)
  r.title = s.Name() + " (" + GameName(s.Key()) + ")";
  full_preview::Open(r);
}

// Converts scenes of `game` into the work folder; then they are in the mod, or (watch) only played.
void Convert(const std::string& game, const std::vector<std::string>& keys, bool watch) {
  if (keys.empty() || !ConvertersReady()) return;
  std::string want;
  for (const std::string& k : keys) want += (want.empty() ? "" : ",") + SceneNumber(k);
  const fs::path out = Work() / (watch ? L"one" : L"new");
  std::error_code ec;
  fs::remove_all(out, ec);
  g_note.clear();
  RunToolJson(L"cutscene_port.py", {L"convert", L"--game", Wide(game), L"--src", disc_list::PathFor(game), L"--scenes", Wide(want), L"--out",
                                    out.wstring(), L"--game-pac", (fs::path(g_game) / L"pac").wstring(), L"--svrmod", SvrmodExe()},
              [out, watch](int code, const std::string& text) {
                Json j;
                const bool json = ParseJson(text, j);
                auto scenes = ReadFolder(out);
                std::error_code ec;
                fs::remove_all(out, ec);
                if (scenes.empty()) {
                  g_note = ToolCancelled() ? "Stopped: nothing was added." : "Not converted: " + (json && !j["error"].Str().empty() ? j["error"].Str() : "the converter failed (the log says more)");
                  Status(g_note);
                  return;
                }
                if (watch) {
                  Watch(scenes[0]);
                  return;
                }
                const size_t n = scenes.size();
                for (Scene& s : scenes) g_ticked.erase(s.Key()), Add(std::move(s));
                g_note = std::to_string(n) + (n == 1 ? " scene" : " scenes") + " added." + (code == 0 ? "" : " It stopped before the end.");
                for (const Json& f : j["failed"].items) g_note += "\nNot converted: " + f["name"].Str() + " (" + f["why"].Str() + ")";
                Status(g_note.substr(0, g_note.find('\n')));
              });
}

void List(const std::string& game) {
  if (!ConvertersReady()) return;
  g_list.clear(), g_list_error.clear(), g_ticked.clear();
  g_list_for = game + "|" + Utf8(disc_list::PathFor(game));
  RunToolJson(L"cutscene_port.py", {L"list", L"--game", Wide(game), L"--src", disc_list::PathFor(game), L"--game-pac",
                                    (fs::path(g_game) / L"pac").wstring(), L"--svrmod", SvrmodExe()},
              [](int code, const std::string& text) {
                Json j;
                if (!ParseJson(text, j) || code != 0) {
                  g_list_error = ToolCancelled() ? "Stopped." : !j["error"].Str().empty() ? j["error"].Str() : "The disc couldn't be read (the log says more).";
                  return;
                }
                g_list = j["scenes"].items;
                std::stable_sort(g_list.begin(), g_list.end(), [](const Json& a, const Json& b) { return a["name"].Str() < b["name"].Str(); });
                Status(std::to_string(g_list.size()) + " scenes on the disc.");
              });
}

void Problems(std::vector<Problem>& p) {
  if (!g_m.name[0]) p.push_back(Error("The cutscene mod has no name yet."));
  if (g_m.scenes.empty()) p.push_back(Error("No scenes yet: list a game's scenes, tick some and add them."));
  for (size_t i = 0; i < g_m.scenes.size(); ++i)
    for (size_t k = i + 1; k < g_m.scenes.size(); ++k)
      if (SceneNumber(g_m.scenes[i].Key()) == SceneNumber(g_m.scenes[k].Key()) && g_m.scenes[i].Key() != g_m.scenes[k].Key())
        p.push_back(Warning("\"" + g_m.scenes[i].Name() + "\" is in the mod twice: from " + GameName(g_m.scenes[i].Key()) + " and " +
                            GameName(g_m.scenes[k].Key()) + ". They are the same scene."));
}

bool BuildMod(std::vector<ZipEntry>& files) {
  std::vector<Problem> p;
  Problems(p);
  for (const auto& x : p)
    if (x.error) {
      Status(x.text);
      return false;
    }
  const std::string man = std::string("type=cutscene\nid=") + ModId() + "\nname=" + g_m.name + "\nauthor=" + g_m.author + "\nversion=" +
                          g_m.version + "\n" + MadeWith();
  files.push_back({"manifest.txt", Bytes(man.begin(), man.end())});
  std::string t = "# scene, key, wanted number, script, tracks, category, people, flags, name, description (tabs between)\n";
  for (const Scene& s : g_m.scenes) {
    for (size_t i = 0; i < s.f.size(); ++i) t += (i ? "\t" : "") + s.f[i];
    t += "\n";
    files.push_back({s.f[3], s.evp});
    files.push_back({s.f[4], s.evt});
  }
  files.push_back({"scenes.txt", Bytes(t.begin(), t.end())});
  return true;
}

void SaveTo(const std::wstring& f) {
  std::vector<ZipEntry> files;
  if (!BuildMod(files)) return;
  if (WriteFile(Utf8(f), ZipWrite(files))) Status("Saved " + Utf8(f) + " (add it in the launcher's Mods tab with +).");
  else Status("The cutscene mod could not be written.");
}
void SaveMod() {
  const std::wstring f = PickFile(true, L"Save the cutscene mod", kModFilter, 1, L"svrmod", (Wide(ModId()) + L".svrmod").c_str());
  if (!f.empty()) SaveTo(f);
}
void InstallMod() {
  std::vector<ZipEntry> files;
  if (!BuildMod(files)) return;
  const fs::path dir = fs::path(g_game) / L"Mods" / L"Cutscenes" / fs::u8path(ModId());
  std::string why;
  if (!InstallModFiles(dir, files, &why)) {
    Status("Not installed: " + why);
    return;
  }
  Status("Installed: its scenes are in Story Designer's own sections from the next game start, with their game in front (" + PathStr(dir) + ")." + InstallReport("Cutscenes", dir));
}

// --cutscene-test <file>: name= game= scenes=<n,n,..> (or from=<a converted folder>) watch=<n>[,<key>]; --test-cutscene-save <file.svrmod | install>.
void RunTest() {
  Bytes spec;
  if (!ReadFile(Utf8(g_test_spec), spec) || Busy()) return;
  const std::string text(spec.begin(), spec.end()), game = Value(text, "game");
  if (g_test_step == 0) {
    g_test_step = 1;
    g_m = Mod();
    std::snprintf(g_m.name, sizeof g_m.name, "%s", Value(text, "name").c_str());
    for (int i = 0; i < 3; ++i)
      if (game == kGames[i]) g_game_pick = i;
    if (const std::string from = Value(text, "from"); !from.empty()) {
      for (Scene& s : ReadFolder(Wide(from))) Add(std::move(s));
      g_note = std::to_string(g_m.scenes.size()) + " scenes read";
      g_test_step = 2;
      if (Value(text, "list") == "1") List(game);
      return;
    }
    List(game);
  } else if (g_test_step == 1) {
    Log("test: " + std::to_string(g_list.size()) + " scenes listed" + (g_list_error.empty() ? "" : ": " + g_list_error));
    g_test_step = 2;
    std::vector<std::string> keys;
    std::string n;
    for (char c : Value(text, "scenes") + ",")
      if (c == ',') {
        if (!n.empty()) keys.push_back(game + "/" + n);
        n.clear();
      } else n += c;
    Convert(game, keys, false);
  } else if (g_test_step == 2) {
    Log("test: " + g_note);
    std::vector<Problem> p;
    Problems(p);
    for (const auto& x : p) Log(std::string("test: ") + (x.error ? "MUST FIX: " : "check: ") + x.text);
    if (g_test_save == L"install") InstallMod();
    else if (!g_test_save.empty()) SaveTo(g_test_save);
    g_test_step = 3;
    if (const std::string w = Value(text, "watch"); !w.empty()) {
      if (const Scene* s = InMod(game + "/" + w.substr(0, w.find(',')))) Watch(*s);
      if (w.find(',') != std::string::npos) full_preview::TestKey(float(std::atof(w.c_str() + w.find(',') + 1)));
    } else if (!g_test_save.empty()) {
      WriteLogTo(g_test_spec + L".log");
      PostMessageW(g_wnd, WM_CLOSE, 0, 0);
    }
  }
}

void Draw() {
  if (!g_test_spec.empty() && g_test_step < 3 && !Busy()) RunTest();
  Heading("Cutscenes", "Scenes for Story Designer from your WWE '13, 2K14 or 2K15 disc. In the game each is in its own section (ATTACK, "
                       "PRE-MATCH ...) after the game's scenes, as [WWE13], [2K14] or [2K15] and its name.");
  std::vector<Problem> problems;
  Problems(problems);
  ImGui::BeginChild("cut_body", ImVec2(0, -48 * g_scale), false);
  ImGui::TextWrapped("Converted: everyone's movement, hands and faces (the scene's own expressions; a scene without any borrows one from "
                     "SvR 2011's talking scenes), the cameras, the props and the pages for your captions. Not converted: speech or sounds - "
                     "Story Designer scenes have typed captions.");
  ImGui::Spacing();
  TextField("Name", g_m.name, sizeof g_m.name, "e.g. WWE '13 backstage rivalries");
  TextField("Author (optional)", g_m.author, sizeof g_m.author);
  TextField("Version (optional)", g_m.version, sizeof g_m.version, "1.0");

  ImGui::SeparatorText("Add scenes from a game disc");
  const std::string game = kGames[g_game_pick];
  ImGui::SetNextItemWidth(260 * g_scale);
  if (ImGui::BeginCombo("##game", GameName(game).c_str())) {
    for (int i = 0; i < 3; ++i)
      if (ImGui::Selectable((GameName(kGames[i]) + (disc_list::PathFor(kGames[i]).empty() ? "  (no disc set)" : "")).c_str(), i == g_game_pick)) g_game_pick = i;
    ImGui::EndCombo();
  }
  ImGui::SameLine();
  const std::wstring disc = disc_list::PathFor(game);
  const bool listed = g_list_for == game + "|" + Utf8(disc);
  if (disc.empty()) {
    if (ImGui::Button("Set its disc in My game discs")) GoTo(PageId::kDiscs);
  } else {
    ImGui::BeginDisabled(Busy());
    if (ImGui::Button(listed ? "List again" : "List its scenes")) List(game);
    ImGui::EndDisabled();
    if (Busy() && !ProgressNow().empty()) {
      ImGui::SameLine();
      if (ImGui::Button("Stop")) CancelTool();
      ImGui::SameLine();
      ImGui::TextDisabled("%s", ProgressNow().c_str());
    }
  }
  if (listed && !g_list_error.empty()) ImGui::TextColored(kBad, "%s", g_list_error.c_str());
  if (listed && !g_list.empty()) {
    ImGui::SetNextItemWidth(220 * g_scale);
    ImGui::InputTextWithHint("##find", "find", g_find, sizeof g_find);
    const std::string find = Lower(g_find);
    const auto shown = [&](const Json& s) {
      return find.empty() || Lower(s["name"].Str() + " " + s["category_name"].Str() + " " + s["text"].Str()).find(find) != std::string::npos;
    };
    ImGui::SameLine();
    if (ImGui::Button("Tick all shown"))
      for (const Json& s : g_list)
        if (shown(s) && !InMod(s["key"].Str()) && !SameInMod(s["key"].Str())) g_ticked.insert(s["key"].Str());
    ImGui::SameLine();
    if (ImGui::Button("Untick all")) g_ticked.clear();
    if (ImGui::BeginTable("scenes", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerV, ImVec2(0, 300 * g_scale))) {
      ImGui::TableSetupScrollFreeze(0, 1);
      ImGui::TableSetupColumn("Scene", ImGuiTableColumnFlags_WidthStretch, 3);
      ImGui::TableSetupColumn("Kind", ImGuiTableColumnFlags_WidthFixed, 110 * g_scale);
      ImGui::TableSetupColumn("People", ImGuiTableColumnFlags_WidthFixed, 55 * g_scale);
      ImGui::TableSetupColumn("Pages", ImGuiTableColumnFlags_WidthFixed, 50 * g_scale);
      ImGui::TableSetupColumn("What happens", ImGuiTableColumnFlags_WidthStretch, 5);
      ImGui::TableSetupColumn("##watch", ImGuiTableColumnFlags_WidthFixed, 70 * g_scale);
      ImGui::TableHeadersRow();
      for (const Json& s : g_list) {
        if (!shown(s)) continue;
        const std::string key = s["key"].Str();
        ImGui::PushID(key.c_str());
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        const Scene* same = SameInMod(key);
        if (InMod(key)) {
          ImGui::TextColored(kWarn, "%s", s["name"].Str().c_str());
          ImGui::SameLine();
          ImGui::TextDisabled("in the mod");
        } else {
          bool on = g_ticked.count(key) != 0;
          if (ImGui::Checkbox(s["name"].Str().c_str(), &on)) {
            if (on) g_ticked.insert(key);
            else g_ticked.erase(key);
          }
          if (same) {
            ImGui::SameLine();
            ImGui::TextDisabled("same as the one from %s", GameName(same->Key()).c_str());
          }
        }
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(s["category_name"].Str().c_str());
        ImGui::TableNextColumn();
        ImGui::Text("%d", int(s["people"].items.size()));
        ImGui::TableNextColumn();
        ImGui::Text("%d", s["pages"].Int());
        ImGui::TableNextColumn();
        std::string what = s["text"].Str();
        if (const size_t at = what.rfind("   "); at != std::string::npos) what = what.substr(at + 3);  // (after CAST: TALKING: FIGHTING:)
        ImGui::TextDisabled("%s", what.c_str());
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", s["text"].Str().c_str());
        ImGui::TableNextColumn();
        ImGui::BeginDisabled(Busy());
        if (ImGui::SmallButton("Watch")) {
          if (const Scene* have = InMod(key)) Watch(*have);
          else Convert(game, {key}, true);
        }
        ImGui::EndDisabled();
        ImGui::PopID();
      }
      ImGui::EndTable();
    }
    ImGui::BeginDisabled(Busy() || g_ticked.empty());
    if (ImGui::Button(("Add the ticked scenes (" + std::to_string(g_ticked.size()) + ")").c_str())) Convert(game, {g_ticked.begin(), g_ticked.end()}, false);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextDisabled("About 10 seconds a scene. The three games share these scenes: one of them is enough.");
  }
  if (!g_note.empty()) ImGui::TextWrapped("%s", g_note.c_str());

  ImGui::SeparatorText(("In this mod: " + std::to_string(g_m.scenes.size()) + (g_m.scenes.size() == 1 ? " scene" : " scenes")).c_str());
  size_t total = 0;
  int remove = -1;
  if (!g_m.scenes.empty() && ImGui::BeginTable("mine", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV)) {
    ImGui::TableSetupColumn("Scene", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("From", ImGuiTableColumnFlags_WidthFixed, 90 * g_scale);
    ImGui::TableSetupColumn("People", ImGuiTableColumnFlags_WidthFixed, 55 * g_scale);
    ImGui::TableSetupColumn("Size", ImGuiTableColumnFlags_WidthFixed, 80 * g_scale);
    ImGui::TableSetupColumn("##do", ImGuiTableColumnFlags_WidthFixed, 150 * g_scale);
    ImGui::TableHeadersRow();
    for (int i = 0; i < int(g_m.scenes.size()); ++i) {
      const Scene& s = g_m.scenes[size_t(i)];
      total += s.evp.size() + s.evt.size();
      ImGui::PushID(i);
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::TextUnformatted(s.Name().c_str());
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", s.f[9].c_str());
      ImGui::TableNextColumn();
      ImGui::TextUnformatted(GameName(s.Key()).c_str());
      ImGui::TableNextColumn();
      ImGui::Text("%d", s.People());
      ImGui::TableNextColumn();
      ImGui::TextUnformatted(Human(s.evp.size() + s.evt.size()).c_str());
      ImGui::TableNextColumn();
      if (ImGui::SmallButton("Watch")) Watch(s);
      ImGui::SameLine();
      if (ImGui::SmallButton("Remove")) remove = i;
      ImGui::PopID();
    }
    ImGui::EndTable();
    ImGui::TextDisabled("%s before packing", Human(total).c_str());
  }
  if (remove >= 0) g_m.scenes.erase(g_m.scenes.begin() + remove), Touch();
  ImGui::Spacing();
  DrawProblems(problems);
  ImGui::EndChild();
  switch (ModButtons(problems, false)) {
    case 1: SaveMod(); break;
    case 2: InstallMod(); break;
  }
}

std::string StateText() {
  std::string t = std::string(g_m.name) + "|" + g_m.author + "|" + g_m.version;
  for (const Scene& s : g_m.scenes) t += "|" + s.Key() + " " + std::to_string(s.evt.size());
  return t;
}

void Reset() { g_m = Mod(), g_ticked.clear(), g_note.clear(); }

void WriteProject(ProjectOut& out) {
  out.Key("name", g_m.name);
  out.Key("author", g_m.author);
  out.Key("version", g_m.version);
  if (out.keys_only || g_m.scenes.empty()) return;
  std::string t;
  for (const Scene& s : g_m.scenes) {
    for (size_t i = 0; i < s.f.size(); ++i) t += (i ? "\t" : "") + s.f[i];
    t += "\n";
    out.files.push_back({s.f[3], s.evp});
    out.files.push_back({s.f[4], s.evt});
  }
  out.files.push_back({"scenes.txt", Bytes(t.begin(), t.end())});
}

bool Read(const ProjectIn& in) {  // (a project or a .svrmod: the same files)
  Reset();
  std::snprintf(g_m.name, sizeof g_m.name, "%s", in.Get("name").c_str());
  std::snprintf(g_m.author, sizeof g_m.author, "%s", in.Get("author").c_str());
  std::snprintf(g_m.version, sizeof g_m.version, "%s", in.Get("version").empty() ? "1.0" : in.Get("version").c_str());
  if (const ZipEntry* e = in.Find("scenes.txt"))
    g_m.scenes = ReadScenes(std::string(e->data.begin(), e->data.end()), [&](const std::string& f, Bytes& b) {
      const ZipEntry* x = in.Find(f);
      if (x) b = x->data;
      return x != nullptr;
    });
  return true;
}

}  // namespace

void TestStart(const std::wstring& spec, const std::wstring& save) { g_test_spec = spec, g_test_save = save; }

PageHooks hooks = {"cutscene", Draw, Problems, Reset, StateText, WriteProject, Read, Read};

}  // namespace cutscenes_page
}  // namespace mm
