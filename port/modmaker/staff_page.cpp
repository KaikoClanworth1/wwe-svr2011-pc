// Staff page (the game: superstar_mods.cpp LoadStaffMods, svrfmt/staff_limits.h): a referee or a ring announcer an
// arena can bring (the Arena page's Referee / Ring announcer pickers). The mod is manifest.txt (type=staff, role=,
// name=) and ch.pac, a character model pac - a superstar mod's model (its attire 1) or any model pac. It installs into
// <game>\Mods\Staff\<id>. The game keeps the role's own id and draws this model for it; the model must be no bigger
// than the game's own model for that role (its small model window - a bigger one crashed the match load), else the
// game leaves it out: Reduce detail on the Superstar page makes a model smaller. Commentators can't be staff mods.
#include <cstdio>
#include <cstring>

#include "app.h"
#include "mod_check.h"
#include "svrfmt/pac.h"
#include "svrfmt/staff_limits.h"
#include "svrfmt/zip_write.h"

namespace mm {
namespace staff_page {

using namespace svrfmt;

namespace {

const char* const kRoles[][2] = {{"referee", "Referee"}, {"ring_announcer", "Ring announcer"}};

struct Staff {
  char name[64] = "", author[64] = "", version[16] = "1.0";
  int role = 0;
  Bytes pac;            // ch.pac
  std::string source;   // where it came from (file name)
  uint32_t body = 0;    // its attire-1 body model's size (0: none)
};
Staff g_s;
std::wstring g_test_spec, g_test_save;  // --staff-test <file> (name= role= model=<pac or .svrmod>), --test-staff-save

// The attire-1 body model's size: a superstar's (EMD "<id>02") or a stock staff pac's ("<id>00").
uint32_t BodySize(const Bytes& pac) {
  std::vector<EpacRow> rows;
  if (pac.size() < 0x4000 || !EpacTable(Bytes(pac.begin(), pac.begin() + 0x4000), pac.size(), rows)) return 0;
  for (const char want : {'2', '0'})
    for (const auto& r : rows)
      if (r.group.rfind("EMD", 0) == 0 && r.name.size() == 8 && r.name[6] == '0' && r.name[7] == want) return r.size;
  return 0;
}

// A model from a .pac or a superstar mod (.svrmod: its ch.pac, its name if none yet).
bool LoadModel(const std::wstring& file) {
  Bytes b;
  if (!ReadFile(Utf8(file), b)) return false;
  Bytes pac;
  std::string name;
  if (b.size() > 4 && !std::memcmp(b.data(), "PK", 2)) {
    std::vector<ZipEntry> files;
    if (!ZipRead(b, files)) return false;
    for (auto& e : files) {
      if (e.name == "ch.pac") pac = std::move(e.data);
      else if (e.name == "manifest.txt") name = Value(std::string(e.data.begin(), e.data.end()), "name");
    }
  } else {
    pac = std::move(b);
  }
  const uint32_t body = BodySize(pac);
  if (!body) return false;
  g_s.pac = std::move(pac);
  g_s.body = body;
  g_s.source = Utf8(fs::path(file).filename().wstring());
  if (!g_s.name[0] && !name.empty()) std::snprintf(g_s.name, sizeof g_s.name, "%s", name.c_str());
  Touch();
  return true;
}

std::string StaffId() { return IdFrom(g_s.name, "staff"); }

void Problems(std::vector<Problem>& p) {
  if (!g_s.name[0]) p.push_back(Error("The staff mod has no name yet."));
  if (g_s.pac.empty()) {
    p.push_back(Error("No model yet: pick a character model pac or a superstar mod."));
    return;
  }
  const uint32_t max = StaffBodyMax(kRoles[g_s.role][0]);
  if (g_s.body > max)
    p.push_back(Error("The model is " + std::to_string(g_s.body / 1024) + " KB; a " + kRoles[g_s.role][1] + " takes " +
                      std::to_string(max / 1024) + " KB at most (the game's own model's size) - the game would leave "
                      "it out. Make the model smaller with Reduce detail on the Superstar page, then pick it again."));
}

bool BuildMod(std::vector<ZipEntry>& files) {
  std::vector<Problem> p;
  Problems(p);
  for (const auto& x : p)
    if (x.error) {
      Status(x.text);
      return false;
    }
  const std::string man = std::string("type=staff\nid=") + StaffId() + "\nname=" + g_s.name + "\nrole=" +
                          kRoles[g_s.role][0] + "\nauthor=" + g_s.author + "\nversion=" + g_s.version + "\n" + MadeWith();
  files.push_back({"manifest.txt", Bytes(man.begin(), man.end())});
  files.push_back({"ch.pac", g_s.pac});
  return true;
}

void SaveMod() {
  std::vector<ZipEntry> files;
  if (!BuildMod(files)) return;
  const std::wstring f = PickFile(true, L"Save the staff mod", kModFilter, 1, L"svrmod", (Wide(StaffId()) + L".svrmod").c_str());
  if (f.empty()) return;
  if (WriteFile(Utf8(f), ZipWrite(files))) Status("Saved " + Utf8(f) + " (add it in the launcher's Mods tab with +).");
  else Status("The staff mod could not be written.");
}

void InstallMod() {
  std::vector<ZipEntry> files;
  if (!BuildMod(files)) return;
  const fs::path dir = fs::path(g_game) / L"Mods" / L"Staff" / fs::u8path(StaffId());
  std::string why;
  if (!InstallModFiles(dir, files, &why)) {
    Status("Not installed: " + why);
    return;
  }
  Status(std::string("Installed: pick it as an arena's ") + kRoles[g_s.role][1] + " on the Arena page (" + PathStr(dir) +
         ")." + InstallReport("Staff", dir));
}

// --staff-test <file>: name= role= model=; --test-staff-save <file.svrmod | install>; the Mod Maker closes after.
void RunTest() {
  Bytes spec;
  if (!ReadFile(Utf8(g_test_spec), spec)) {
    Log("test: no staff spec " + Utf8(g_test_spec));
    return;
  }
  const std::string text(spec.begin(), spec.end());
  g_s = Staff();
  std::snprintf(g_s.name, sizeof g_s.name, "%s", Value(text, "name").c_str());
  if (Value(text, "role") == "ring_announcer") g_s.role = 1;
  if (!LoadModel(Wide(Value(text, "model")))) Log("test: no usable model " + Value(text, "model"));
  std::vector<Problem> p;
  Problems(p);
  for (const auto& x : p) Log(std::string("test: ") + (x.error ? "MUST FIX: " : "check: ") + x.text);
  if (!g_test_save.empty()) {
    if (g_test_save == L"install") InstallMod();
    else {
      std::vector<ZipEntry> files;
      if (BuildMod(files) && WriteFile(Utf8(g_test_save), ZipWrite(files))) Log("test: saved " + Utf8(g_test_save));
      else Log("test: staff mod NOT saved");
    }
    WriteLogTo(g_test_save == L"install" ? g_test_spec + L".log" : g_test_save + L".log");
    PostMessageW(g_wnd, WM_CLOSE, 0, 0);
  }
}

void Draw() {
  if (!g_test_spec.empty()) {
    RunTest();
    g_test_spec.clear();
  }
  Heading("Staff", "A referee or a ring announcer an arena brings: pick it on the Arena page. The game keeps its own "
                   "people and draws this model for them. Commentators can't be changed.");
  std::vector<Problem> problems;
  Problems(problems);
  ImGui::BeginChild("staff_body", ImVec2(0, -48 * g_scale), false);
  TextField("Name", g_s.name, sizeof g_s.name, "e.g. Referee Earl");
  ImGui::SetNextItemWidth(320 * g_scale);
  if (ImGui::BeginCombo("Role", kRoles[g_s.role][1])) {
    for (int i = 0; i < 2; ++i)
      if (ImGui::Selectable(kRoles[i][1], g_s.role == i)) g_s.role = i, Touch();
    ImGui::EndCombo();
  }
  TextField("Author (optional)", g_s.author, sizeof g_s.author);
  TextField("Version (optional)", g_s.version, sizeof g_s.version, "1.0");
  ImGui::Separator();
  if (ImGui::Button("Pick a model...", ImVec2(220 * g_scale, 0))) {
    static const COMDLG_FILTERSPEC kModel[2] = {{L"Superstar mod or model pac (*.svrmod; *.pac)", L"*.svrmod;*.pac"},
                                                {L"All files", L"*.*"}};
    const auto f = PickFile(false, L"The staff mod's model", kModel, 2);
    if (!f.empty() && !LoadModel(f)) Status("That file has no character model with an attire 1 body.");
  }
  ImGui::SameLine();
  if (g_s.pac.empty()) ImGui::TextDisabled("none yet");
  else
    ImGui::Text("%s - its body model %u KB (a %s takes %u KB at most)", g_s.source.c_str(), g_s.body / 1024,
                kRoles[g_s.role][1], StaffBodyMax(kRoles[g_s.role][0]) / 1024);
  Hint("Its attire 1 body model is used. A ported superstar is usually too big for these roles: the game loads them in "
       "a small model window of their own. Make it smaller with Reduce detail on the Superstar page.");
  ImGui::Spacing();
  DrawProblems(problems);
  ImGui::EndChild();
  switch (ModButtons(problems, false)) {
    case 1: SaveMod(); break;
    case 2: InstallMod(); break;
  }
}

std::string StateText() {
  return std::string(g_s.name) + "|" + g_s.author + "|" + g_s.version + "|" + std::to_string(g_s.role) + "|" + g_s.source +
         "|" + std::to_string(g_s.pac.size());
}

void Reset() { g_s = Staff(); }

void WriteProject(ProjectOut& out) {
  out.Key("name", g_s.name);
  out.Key("role", kRoles[g_s.role][0]);
  out.Key("author", g_s.author);
  out.Key("version", g_s.version);
  out.Key("source", g_s.source);
}

bool Read(const ProjectIn& in, bool mod) {
  g_s = Staff();
  std::snprintf(g_s.name, sizeof g_s.name, "%s", in.Get("name").c_str());
  std::snprintf(g_s.author, sizeof g_s.author, "%s", in.Get("author").c_str());
  std::snprintf(g_s.version, sizeof g_s.version, "%s", in.Get("version").c_str());
  if (!g_s.version[0]) std::snprintf(g_s.version, sizeof g_s.version, "1.0");
  g_s.role = in.Get("role") == "ring_announcer" ? 1 : 0;
  if (mod)
    if (const ZipEntry* e = in.Find("ch.pac")) {
      g_s.pac = e->data;
      g_s.body = BodySize(g_s.pac);
      g_s.source = "ch.pac";
    }
  return true;
}

}  // namespace

void TestStart(const std::wstring& spec, const std::wstring& save) {
  g_test_spec = spec;
  g_test_save = save;
}

PageHooks hooks = {
    "staff", Draw, Problems, Reset, StateText, WriteProject,
    [](const ProjectIn& in) { return Read(in, false); },
    [](const ProjectIn& in) { return Read(in, true); },
};

}  // namespace staff_page
}  // namespace mm
