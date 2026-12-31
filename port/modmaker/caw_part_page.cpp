// Create A Superstar glasses from an OBJ and a PNG (the game: caw_parts.cpp, docs/CAW_PARTS.md). The mod (manifest.txt
// type=cawpart) is made by tools/caw_part.py; it installs into <game>\Mods\CawParts\<id>.
#include <cstdio>
#include <filesystem>
#include <functional>

#include "app.h"
#include "json.h"
#include "tool_run.h"
#include "svrfmt/char_fbx.h"

namespace mm {
namespace caw_part_page {

using namespace svrfmt;

namespace {

struct Part {
  char name[64] = "";
  std::wstring obj, png;
  int category = 18;  // Create A Superstar's category: 18 glasses, 44 ear piercings (caw_part.py SIMPLE), clothing (caw_cloth.py)
  int stock = 0;      // (clothing) the game's part it is reshaped from: its place in the category's list, from 0
  std::wstring cloth_dir;             // (clothing) the folder the game's part was exported to (cloth.json: its colour textures)
  std::string cloth_keys;             // (clothing) the shape keys of that export, by name ("taller, shorter ..."; "" = none)
  std::string cloth_keys_note;        // (clothing) the export's sentence about them (cloth.json "shape_keys_note")
  std::map<int, std::wstring> pngs;   // (clothing) a picture per colour texture id (caw_cloth.py --png-<id>)
};
Part g_p;
// The kinds of part the page can make. A kind is offered only once one part of it has loaded in the game (Main, 29 Dec);
// until then it shows with SVR2011_TEST_CAW_KINDS=1 only, marked not tried.
struct Kind {
  int category;
  const char* name;
  bool seen;
  bool cloth;  // clothing: one of the game's own reshaped (tools/caw_cloth.py - the HCTP weapons chat, 29 Dec): the stock part's
               // bones, weights and lists are kept and only its points moved, so every object keeps its number of points
};
// (the clothing lists are split by who wears them, not by garment - hctp-weapons, 29 Dec, from the disc: 22 men's tops, 21 and 11
// women's tops, 24 jackets and coats, 25 one-pieces, 31 men's legwear (shorts to long trousers), 32 women's (skirts to trousers).
// The game's own row names aren't read yet: these say what a list holds)
constexpr Kind kKinds[] = {{18, "Glasses", true, false},
                           {44, "Ear piercing (not tried in the game yet)", false, false},
                           {22, "Men's top (not tried in the game yet)", false, true},
                           {21, "Women's top (not tried in the game yet)", false, true},
                           {24, "Jacket or coat (not tried in the game yet)", false, true},
                           {25, "One-piece (not tried in the game yet)", false, true},
                           {11, "Women's top, second list (not tried in the game yet)", false, true},
                           {31, "Men's legwear (not tried in the game yet)", false, true},
                           {32, "Women's legwear (not tried in the game yet)", false, true}};
const Kind& KindNow() {
  for (const Kind& k : kKinds)
    if (k.category == g_p.category) return k;
  return kKinds[0];
}
bool AllKinds() {
  static const bool test = _wgetenv(L"SVR2011_TEST_CAW_KINDS") != nullptr;
  return test;
}

// --caw-part-test <file>: lines obj= png= name=; --test-caw-part-save <.svrmod, or "install">: made once, then it closes.
std::wstring g_test_spec, g_test_save;

const COMDLG_FILTERSPEC kObjFilter[1] = {{L"OBJ model (*.obj)", L"*.obj"}};
const COMDLG_FILTERSPEC kClothFilter[1] = {{L"The reshaped clothing (*.fbx, *.obj)", L"*.fbx;*.obj"}};

std::string PartId() { return IdFrom(g_p.name[0] ? g_p.name : "glasses", "glasses"); }

fs::path WorkDir() {
  std::error_code ec;
  const fs::path d = fs::temp_directory_path(ec) / L"SvR2011 Mod Maker CAW parts" / L"build";
  fs::create_directories(d, ec);
  return d;
}

void Problems(std::vector<Problem>& p) {
  std::error_code ec;
  if (g_game.empty()) p.push_back(Error("Making a part reads a stock pair of glasses: set the game folder first."));
  if (!g_p.name[0]) p.push_back(Error("Give the glasses a name."));
  const bool cloth = KindNow().cloth;  // (clothing: a new shape, a new picture, or both - what is not given stays the game's)
  if (cloth && g_p.obj.empty() && g_p.png.empty() && g_p.pngs.empty()) p.push_back(Error("Pick the reshaped model, a new picture, or both."));
  for (const auto& [id, f] : g_p.pngs)
    if (cloth && !fs::exists(f, ec)) p.push_back(Error("A picture isn't there any more: " + Utf8(f)));
  if (g_p.obj.empty()) { if (!cloth) p.push_back(Error("Pick the OBJ model.")); }
  else if (!fs::exists(g_p.obj, ec)) p.push_back(Error("The OBJ model isn't there any more: " + Utf8(g_p.obj)));
  if (g_p.png.empty()) { if (!cloth) p.push_back(Error("Pick the picture.")); }
  else if (!fs::exists(g_p.png, ec)) p.push_back(Error("The picture isn't there any more: " + Utf8(g_p.png)));
}

// caw_part make into a work folder, its files handed on (UI thread).
void Build(std::function<void(std::vector<ZipEntry>)> done) {
  if (!ConvertersReady()) return;
  std::error_code ec;
  const fs::path out = WorkDir() / fs::u8path(PartId());
  fs::remove_all(out, ec);
  const std::string made = MadeWith();
  const size_t eq = made.find('=');
  const bool cloth = KindNow().cloth;
  std::vector<std::wstring> args = {L"make", L"--game-pac", (fs::path(g_game) / L"pac").wstring(),
                                    L"--out", out.wstring(), L"--id", Wide(PartId()), L"--name", Wide(g_p.name),
                                    L"--made-with", Wide(made.substr(eq + 1, made.find('\n') - eq - 1)),
                                    L"--category", std::to_wstring(g_p.category)};
  const bool from_fbx = cloth && Utf8(fs::path(g_p.obj).extension().wstring()) != ".obj" && !g_p.obj.empty();
  if (from_fbx) {  // (clothing from an FBX: its pieces read here, in the game's axes, for --model)
    const fs::path in = WorkDir() / L"cloth_in.json";
    std::error_code mk;
    fs::create_directories(WorkDir(), mk);
    std::vector<std::string> lines;
    std::string err;
    const bool ok = ClothFbxToModel(PathStr(fs::path(g_p.obj)), PathStr(in), lines, err);
    for (const auto& l : lines) Log("clothing FBX: " + l);
    if (!ok) {
      Status(err);
      return;
    }
    args.push_back(L"--model"), args.push_back(in.wstring());
  } else if (!g_p.obj.empty()) {
    args.push_back(L"--obj"), args.push_back(g_p.obj);
  }
  if (!g_p.png.empty()) args.push_back(L"--png"), args.push_back(g_p.png);
  if (cloth) args.push_back(L"--template"), args.push_back(std::to_wstring(g_p.stock));
  if (cloth)
    for (const auto& [id, f] : g_p.pngs) args.push_back(L"--png-" + std::to_wstring(id)), args.push_back(f);
  const std::string project = ModProjectText(PageId::kCawPart);
  RunToolJson(cloth ? L"caw_cloth.py" : L"caw_part.py", args, [done, project, out](int code, const std::string& text) {
    Json j;
    ParseJson(text, j);
    if (code != 0 || !j["ok"].b) {
      Status("The glasses could not be made: " + (j["error"].Str().empty() ? std::string("see the log") : j["error"].Str()));
      return;
    }
    std::vector<ZipEntry> files;
    std::error_code ec2;
    for (fs::directory_iterator it(out, ec2), end; it != end && !ec2; it.increment(ec2)) {
      if (!it->is_regular_file(ec2)) continue;
      Bytes d;
      if (!ReadFile(PathStr(it->path()), d)) {
        Status("The glasses could not be read back from " + PathStr(it->path()));
        return;
      }
      files.push_back({Utf8(it->path().filename().wstring()), std::move(d)});
    }
    AddModProject(files, project);
    done(std::move(files));
  });
}

// (clothing) The game's own part written out to reshape: shape.obj, its colour pictures, cloth.json (caw_cloth.py export).
void ExportStockTo(const std::wstring& dir, std::function<void()> after = nullptr);
void ExportStock() {
  if (!ConvertersReady() || g_game.empty()) return;
  const std::wstring dir = PickFolder(L"A folder for the game's part (shape.obj and its pictures)");
  if (dir.empty()) return;
  ExportStockTo(dir);
}
// The body sizes the game noted while the template was worn and the BODY sliders moved (src/caw_body.cpp): the export
// makes the shape keys from them. The game writes the file only when this folder is there at its start.
// The sentence after "move each slider to both ends", should the played row show that a slider alone does not make the
// game note the body (src/caw_body.cpp notes it at the game's copy of the part): then " After each move take the part off
// and put it on again." goes here (Main, 30 Dec). Empty until that row is played.
const char* const kSliderStep = "";
// caw_cloth.py's sentence for an export without shape keys (cloth.json "shape_keys_note"), in the page's words.
std::string NoKeysWhy(const std::string& note) {
  if (note.rfind("no body of this part", 0) == 0) return "the game has noted bodies, but none for this template";
  if (note.rfind("the bodies noted are the stock one", 0) == 0) return "no slider was moved while the template was worn";
  if (note.rfind("no ", 0) == 0 || note.empty()) return "the game has not noted any body yet";
  return note;
}
fs::path BodyFile() {
  const fs::path dir = fs::path(g_game) / L"Mods" / L".convert";
  static fs::path made;  // (asked by every drawn frame: the folder is made once, and never without a game folder)
  if (std::error_code ec; !g_game.empty() && made != dir) fs::create_directories(dir, ec), made = dir;
  return dir / L"caw_body.txt";
}
void ExportStockTo(const std::wstring& dir, std::function<void()> after) {
  RunToolJson(L"caw_cloth.py", {L"export", L"--game-pac", (fs::path(g_game) / L"pac").wstring(), L"--category", std::to_wstring(g_p.category),
                                 L"--template", std::to_wstring(g_p.stock), L"--out", dir, L"--body", BodyFile().wstring()},
              [dir, after](int code, const std::string& text) {
                Json j;
                ParseJson(text, j);
                if (code != 0 || !j["ok"].b) Status("The part could not be written out: " + (j["error"].Str().empty() ? std::string("see the log") : j["error"].Str()));
                else {
                  g_p.cloth_dir = dir;
                  g_p.cloth_keys.clear(), g_p.cloth_keys_note.clear();
                  {  // (what the export says about the shape keys: cloth.json "shape_keys", "shape_keys_note")
                    Bytes d;
                    Json c;
                    if (ReadFile(PathStr(fs::path(dir) / L"cloth.json"), d) && ParseJson(std::string(d.begin(), d.end()), c)) {
                      for (const auto& k : c["shape_keys"].items) g_p.cloth_keys += (g_p.cloth_keys.empty() ? "" : ", ") + k.Str();
                      g_p.cloth_keys_note = c["shape_keys_note"].Str();
                    }
                    Log("clothing: shape keys: " + (g_p.cloth_keys.empty() ? std::string("none") : g_p.cloth_keys) +
                        (g_p.cloth_keys_note.empty() ? "" : " (" + g_p.cloth_keys_note + ")"));
                  }
                  // (the same part as an FBX on the superstar's skeleton: it bends with the bones in Blender, and may be
                  // rebuilt freely - points added or removed - where the OBJ only lets them move)
                  std::map<std::string, std::string> pics;
                  std::error_code ec;
                  for (const auto& [tex, id] : {std::pair<const char*, int>{"u_body", 1000}, {"l_arm", 1003}, {"r_arm", 1004}, {"bottoms", 1016}, {"jacket", 1019}})
                    if (const fs::path f = fs::path(dir) / (L"colour_" + std::to_wstring(id) + L".png"); fs::exists(f, ec)) pics[tex] = PathStr(f);
                  CharExportReport rep;
                  const bool wrote = ExportClothFbx(PathStr(fs::path(dir) / L"cloth_model.json"), PathStr(fs::path(dir)), "shape", pics, rep);
                  for (const auto& w : rep.warnings) Log("clothing FBX: " + w);
                  if (wrote) Log("clothing FBX: shape.fbx, " + std::to_string(rep.bones) + " bones, " + std::to_string(rep.vertices) + " points, " + std::to_string(rep.shape_keys) + " shape keys");
                  Status("Written to " + Utf8(dir) + (wrote ? ": open shape.fbx in Blender (it bends with the skeleton), change it, export it as FBX and pick it as the model here. shape.obj is the same part without bones."
                                                         : ": open shape.obj in Blender, move its points (add or remove none), save it and pick it as the model here."));
                }
                if (after) after();
              });
}

// (clothing) The colour textures of the exported part (cloth.json "colour_textures": most T-shirts have three - the body
// and the two sleeves - and one picture alone would change the body only); the names are the tool's, for the maker.
// (which of 1003 / 1004 is the left arm is not known until the HCTP weapons chat's red / blue test shirt has been seen)
std::vector<int> ClothTextures() {
  static std::wstring of;
  static std::vector<int> ids;
  if (of == g_p.cloth_dir) return ids;
  of = g_p.cloth_dir, ids.clear();
  Bytes d;
  Json j;
  if (g_p.cloth_dir.empty() || !ReadFile(PathStr(fs::path(g_p.cloth_dir) / L"cloth.json"), d) || !ParseJson(std::string(d.begin(), d.end()), j)) return ids;
  for (const auto& t : j["colour_textures"].items) {
    const int id = t.type == Json::Type::kObject ? t["id"].Int(0) : t.Int(0);
    if (id > 0) ids.push_back(id);
  }
  return ids;
}
const char* ClothTextureName(int id) {
  return id == 1000 ? "the body" : id == 1003 ? "a sleeve" : id == 1004 ? "the other sleeve" : id == 1016 ? "the bottoms" : id == 1019 ? "the jacket" : "another piece";
}

void InstallFiles(const std::vector<ZipEntry>& files, const std::string& id) {
  const fs::path dir = fs::path(g_game) / L"Mods" / L"CawParts" / fs::u8path(id);
  std::string why;
  if (!InstallModFiles(dir, files, &why)) {
    Status("Not installed: " + why);
    return;
  }
  Status("Installed: the glasses are at the end of Create A Superstar's list from the next game start (" + PathStr(dir) + ").");
}

void SavePack() {
  const std::wstring f = PickFile(true, L"Save the glasses", kModFilter, 1, L"svrmod", (Wide(PartId()) + L".svrmod").c_str());
  if (f.empty()) return;
  Build([f](std::vector<ZipEntry> files) {
    if (WriteFile(Utf8(f), ZipWrite(files))) Status("Saved " + Utf8(f) + " (add it in the launcher's Mods tab with +).");
    else Status("The glasses could not be written.");
  });
}

void InstallPack() {
  const std::string id = PartId();
  Build([id](std::vector<ZipEntry> files) { InstallFiles(files, id); });
}

void TestRun() {
  if (g_test_spec.empty() || Busy()) return;
  Bytes d;
  const std::wstring spec = g_test_spec;
  g_test_spec.clear();
  if (!ReadFile(Utf8(spec), d)) {
    Log("test: no CAW part spec");
    PostMessageW(g_wnd, WM_CLOSE, 0, 0);
    return;
  }
  const std::string s(d.begin(), d.end());
  std::wstring export_to;
  for (size_t at = 0; at < s.size();) {
    size_t e = s.find('\n', at);
    if (e == std::string::npos) e = s.size();
    std::string line = s.substr(at, e - at);
    at = e + 1;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
    if (k == "obj") g_p.obj = Wide(v);
    else if (k == "png") g_p.png = Wide(v);
    else if (k == "name") std::snprintf(g_p.name, sizeof g_p.name, "%s", v.c_str());
    else if (k == "category") g_p.category = std::atoi(v.c_str());   // (clothing: 22 T-shirts, 32 trousers ...)
    else if (k == "stock") g_p.stock = std::atoi(v.c_str());
    else if (k == "export") export_to = Wide(v);                    // (clothing: Export it for Blender... into this folder first)
  }
  Touch();
  const std::wstring save = g_test_save;
  g_test_save.clear();
  auto finish = [save] {
    if (save.empty()) return;  // (only filled in: for a shot of the page)
    const std::string id = PartId();
    Build([save, id](std::vector<ZipEntry> files) {
      if (save == L"install") InstallFiles(files, id);
      else if (WriteFile(Utf8(save), ZipWrite(files))) Log("test: saved " + Utf8(save));
      PostMessageW(g_wnd, WM_CLOSE, 0, 0);
    });
  };
  if (!export_to.empty()) ExportStockTo(export_to, finish);
  else finish();
}

void Draw() {
  TestRun();
  Heading("CAW Mode", "Your own parts for Create A Superstar: glasses from a model of your own, and clothing reshaped from the game's own pieces.");
  std::vector<Problem> problems;
  Problems(problems);
  ImGui::BeginChild("caw_part_body", ImVec2(0, -48 * g_scale), false);
  if (PythonExe().empty() || ToolsDir().empty()) {
    ImGui::TextWrapped("This page needs the Mod Maker tools (Python).");
    if (ImGui::Button("Open Mod Maker tools")) OpenToolsPanel();
    ImGui::Spacing();
  }
  ImGui::SetNextItemWidth(320 * g_scale);
  if (ImGui::InputText("Name", g_p.name, sizeof g_p.name)) Touch();
  if (AllKinds() || g_p.category != 18) {  // (more kinds than glasses: shown once one is offered)
    ImGui::SetNextItemWidth(320 * g_scale);
    if (ImGui::BeginCombo("Kind", KindNow().name)) {
      for (const Kind& k : kKinds)
        if ((k.seen || AllKinds()) && ImGui::Selectable(k.name, k.category == g_p.category)) g_p.category = k.category, g_p.stock = 0, Touch();
      ImGui::EndCombo();
    }
  }
  if (KindNow().cloth) {
    ImGui::SetNextItemWidth(160 * g_scale);
    if (ImGui::InputInt("Start from the game's part number", &g_p.stock)) g_p.stock = std::clamp(g_p.stock, 0, 199), Touch();
    Hint(g_p.category == 31 ? "Its place in Create A Superstar's list for this kind, counted from 0. As read from the disc: 0 to 8 are shorts, 9 to 20 knee length, from 21 on long trousers."
         : g_p.category == 32 ? "Its place in Create A Superstar's list for this kind, counted from 0. As read from the disc: the first ones are skirts and shorts, 21 to 25 long trousers."
                              : "Its place in Create A Superstar's list for this kind, counted from 0.");
    if (ImGui::Button("Export it for Blender...", ImVec2(220 * g_scale, 0))) ExportStock();
    ImGui::TextWrapped("Clothing is one of the game's own pieces, reshaped: export it, change it in Blender, and pick the saved file below. "
                       "shape.fbx comes with the superstar's skeleton, so you can pose it to see how it bends, and its points may be added or removed "
                       "(each object keeps its name; the game's fit is worked out again from the nearest points of the game's piece). "
                       "shape.obj is for moving points only: each object keeps its number of points. "
                       "A picture is optional: without one it keeps the game's. Not worn in a game yet.");
    BodyFile();  // (its folder, so that the game notes the bodies at its next start)
    if (!g_p.cloth_dir.empty() && !g_p.cloth_keys.empty()) {
      // (the export's own sentence - vertices moved, the fit - is in the log)
      ImGui::TextWrapped("Shape keys in shape.fbx: %s. In Blender they show the piece on a taller, shorter, bigger or smaller body.", g_p.cloth_keys.c_str());
    } else {
      ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.78f, 0.35f, 1));
      ImGui::TextWrapped("%sShape keys for bigger and smaller bodies come from the game: start it (again, if it is running - it looks for "
                         "this only when it starts), wear this template in CREATE A SUPERSTAR, open BODY and move each slider to both ends.%s "
                         "Then export it again. Without them the export shows the standard body's fit only.",
                         g_p.cloth_dir.empty() ? "" : ("This export has no shape keys: " + NoKeysWhy(g_p.cloth_keys_note) + ". ").c_str(), kSliderStep);
      ImGui::PopStyleColor();
    }
    const std::vector<int> texs = ClothTextures();
    if (texs.size() > 1) {  // (a picture for each piece; the one Picture... button below would change the first only)
      ImGui::TextDisabled("This one has %d pictures (they were exported as colour_<number>.png):", int(texs.size()));
      for (int id : texs) {
        ImGui::PushID(id);
        if (ImGui::Button("Picture...", ImVec2(110 * g_scale, 0))) {
          const std::wstring f = PickFile(false, L"The picture for this piece", kPictureFilter, 1);
          if (!f.empty()) g_p.pngs[id] = f, Touch();
        }
        ImGui::SameLine();
        const auto it = g_p.pngs.find(id);
        ImGui::Text("%d, %s: %s", id, ClothTextureName(id), it == g_p.pngs.end() ? "the game's" : Utf8(fs::path(it->second).filename().wstring()).c_str());
        if (it != g_p.pngs.end()) {
          ImGui::SameLine();
          if (ImGui::SmallButton("Clear")) g_p.pngs.erase(it), Touch();
        }
        ImGui::PopID();
      }
    }
  }
  ImGui::Spacing();
  if (ImGui::Button(KindNow().cloth ? "Model (.fbx / .obj)..." : "Model (.obj)...", ImVec2(180 * g_scale, 0))) {
    const std::wstring f = KindNow().cloth ? PickFile(false, L"The reshaped clothing (FBX or OBJ)", kClothFilter, 1) : PickFile(false, L"The glasses (OBJ)", kObjFilter, 1);
    if (!f.empty()) g_p.obj = f, Touch();
  }
  ImGui::SameLine();
  ImGui::TextUnformatted(g_p.obj.empty() ? "none" : Utf8(g_p.obj).c_str());
  if (ImGui::Button("Picture...", ImVec2(180 * g_scale, 0))) {
    const std::wstring f = PickFile(false, L"The glasses' picture", kPictureFilter, 1);
    if (!f.empty()) g_p.png = f, Touch();
  }
  ImGui::SameLine();
  ImGui::TextUnformatted(g_p.png.empty() ? "none" : Utf8(g_p.png).c_str());
  ImGui::Spacing();
  if (g_p.category == 18) {  // (these three are about glasses; under a shirt they were wrong)
    ImGui::TextWrapped("The model's first object is the frame and a second one the lenses. It's made to fit the stock glasses' width, facing the way "
                       "Blender's front view does.");
    ImGui::TextWrapped("The glasses are fixed to the head, so they don't follow the face's shape sliders: they can sit wrong on a heavily reshaped face.");
    ImGui::TextWrapped("The player's two colours multiply the picture. On a game without this mod, a Created Superstar wearing them shows the first stock glasses.");
  }
  ImGui::Spacing();
  DrawProblems(problems);
  ImGui::EndChild();
  switch (ModButtons(problems, false)) {
    case 1: SavePack(); break;
    case 2: InstallPack(); break;
  }
}

std::string StateText() {
  return std::string("name=") + g_p.name + "\nobj=" + Utf8(g_p.obj) + "\npng=" + Utf8(g_p.png) + "\ncategory=" + std::to_string(g_p.category) + "\nstock=" + std::to_string(g_p.stock) + "\n" + [] {
           std::string s;
           for (const auto& [id, f] : g_p.pngs) s += "png." + std::to_string(id) + "=" + Utf8(f) + "\n";
           return s;
         }();
}

void Reset() { g_p = Part(); }

void WriteProject(ProjectOut& out) {
  out.Key("name", g_p.name);
  if (g_p.category != 18) out.Key("category", g_p.category);
  if (g_p.stock) out.Key("stock", g_p.stock);
  for (const auto& [id, f] : g_p.pngs) out.File("png." + std::to_string(id), f, "cawpart/png" + std::to_string(id));
  if (!g_p.obj.empty()) out.File("obj", g_p.obj, "caw/part.obj");  // (clothing may have a picture only, or a shape only)
  if (!g_p.png.empty()) out.File("png", g_p.png, "caw/part.png");
}

bool ReadProject(const ProjectIn& in) {
  std::snprintf(g_p.name, sizeof g_p.name, "%s", in.Get("name").c_str());
  g_p.category = 18, g_p.stock = std::clamp(in.GetInt("stock", 0), 0, 199);
  g_p.pngs.clear(), g_p.cloth_dir.clear();
  for (int id : {1000, 1003, 1004, 1016, 1019})
    if (const std::string f = in.Get(("png." + std::to_string(id)).c_str()); !f.empty()) g_p.pngs[id] = in.Extract(f);
  for (const Kind& k : kKinds)
    if (k.category == in.GetInt("category", 18)) g_p.category = k.category;
  if (!in.Get("obj").empty()) g_p.obj = in.Extract(in.Get("obj"));
  if (!in.Get("png").empty()) g_p.png = in.Extract(in.Get("png"));
  return true;
}

// (A finished part can't go back into an OBJ and a picture: its project inside the mod can.)
bool ReadMod(const ProjectIn& in) {
  std::snprintf(g_p.name, sizeof g_p.name, "%s", in.Get("name").c_str());
  return true;
}

}  // namespace

void TestStart(const std::wstring& spec, const std::wstring& save) {
  g_test_spec = spec;
  g_test_save = save;
}

PageHooks hooks = {"cawpart", Draw, Problems, Reset, StateText, WriteProject, ReadProject, ReadMod};

}  // namespace caw_part_page
}  // namespace mm
