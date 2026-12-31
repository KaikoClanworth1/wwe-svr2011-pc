// An arena's own announce table (the user, 26 Dec 2026: "fully custom announce tables"; plan agreed with Main 27 Dec).
// Step a: the game's desk and its cover with the monitors, with the player's own pictures. The packs travel in the
// arena mod as announce_table.pac / announce_lid.pac (svrfmt/announce_desk.h); the manifest says
//   announce_table_model=own        announce_lid_model=own | off
// Step b: the player's own 3D model (FBX / OBJ) for the desk or its cover, fitted to the game's and split along the game's
// seams (svrfmt DeskFromFile). The game's side - handing the picked arena mod's pack out as
// the desk - is weapon_mods.cpp and match_types.cpp ArenaDeskFiles.
#include "app.h"
#include "svrfmt/announce_desk.h"
#include "svrfmt/weapon.h"

namespace mm {
namespace arena_desk {

namespace {

// (on since 30 Dec 2026: own pictures and an own 3D model both seen in a match on exe_m43, the cover taken off, a man whipped onto the desk)
constexpr bool kOwnDesk = true;

struct State {
  std::map<std::string, Image> desk, lid;  // the pictures the player gave, by texture name
  Bytes kept_desk, kept_lid;               // an opened mod's or project's packs
  std::wstring desk_file, lid_file;        // the player's own 3D model for each (empty: the game's shape)
  bool stretch = true;                     // an own model made as wide, high and deep as the game's
  bool reduce = true;                      // an own model with much more detail than the game's cut to near it
  bool no_lid = false;                     // no cover with monitors at all
};
State g_s;
svrfmt::DeskStock g_stock;
std::string g_stock_error, g_stock_for;
std::string g_error;
std::string g_note[2], g_size[2];  // (desk, cover: what the player is told about an own model before saving)
int g_checked = -1;                 // (the state these were worked out for: g_changes)
int g_changes = 0;

bool Stock() {
  const std::string file = PathStr(fs::path(g_game) / L"pac" / L"bg" / L"bgEtc.pac");
  if (g_stock_for != file) g_stock_for = file, g_stock_error.clear(), svrfmt::ReadDeskStock(file, g_stock, &g_stock_error);
  return g_stock_error.empty() && !g_stock.desk.empty();
}

// The pack that goes into the mod: the kept one (or the game's) with the pictures given since; empty: the game's own.
Bytes Pack(bool lid) {
  const auto& pics = lid ? g_s.lid : g_s.desk;
  const Bytes& kept = lid ? g_s.kept_lid : g_s.kept_desk;
  const std::wstring& file = lid ? g_s.lid_file : g_s.desk_file;
  if (pics.empty() && file.empty()) return kept;
  if (!Stock()) return kept;
  Bytes out;
  std::string err;
  if (!file.empty()) {  // (an own model: the file's own pictures; the game's bones, seams and size)
    svrfmt::DeskShape shape;
    shape.file = PathStr(file), shape.stretch = g_s.stretch, shape.reduce = g_s.reduce;
    std::vector<std::string> warnings;
    if (!svrfmt::DeskFromFile(lid ? g_stock.lid : g_stock.desk, g_stock.plain, shape, out, &warnings, &err)) {
      g_error = (lid ? "The cover" : "The desk") + std::string(" can't be made from your 3D file: ") + err;
      return kept;
    }
    for (const auto& w : warnings) {
      Log("announce table: " + w);
      if (w.rfind("Your model is very simple", 0) == 0 || w.rfind("Detail reduced", 0) == 0) g_note[lid] += (g_note[lid].empty() ? "" : "\n") + w;
    }
    if (std::string why; !svrfmt::DeskPackOk(out, lid ? g_stock.lid : g_stock.desk, &why)) {
      g_error = (lid ? "The cover" : "The desk") + std::string(" from your 3D file isn't one the game can take: ") + why;
      return kept;
    }
    if (const size_t mine = svrfmt::DeskPackSize(out), game = svrfmt::DeskPackSize(lid ? g_stock.lid : g_stock.desk); mine > game) {
      char b[400];
      std::snprintf(b, sizeof b, "%s from your 3D file takes %d KB; the game's own takes %d KB. In a match with many weapons the game may have no room "
                                 "for it and show its own %s instead. A simpler model (fewer triangles) is safer.",
                    lid ? "The cover" : "The desk", int((mine + 1023) / 1024), int((game + 1023) / 1024), lid ? "cover" : "desk");
      g_size[lid] = b;
    }
    return out;
  }
  if (!svrfmt::DeskWithPictures(kept.empty() ? (lid ? g_stock.lid : g_stock.desk) : kept, g_stock.plain, pics, out, &err)) {
    g_error = (lid ? "The cover" : "The desk") + std::string(" with your pictures can't be made: ") + err;
    return kept;
  }
  if (std::string why; !svrfmt::DeskPackOk(out, lid ? g_stock.lid : g_stock.desk, &why)) {
    g_error = (lid ? "The cover" : "The desk") + std::string(" with your pictures isn't one the game can take: ") + why;
    return kept;
  }
  // (bigger than the game's own: the weapons share one piece of memory, and how much more fits is not measured)
  if (svrfmt::DeskPackSize(out) > svrfmt::DeskPackSize(lid ? g_stock.lid : g_stock.desk))
    g_error = (lid ? "The cover" : "The desk") + std::string(" is bigger than the game's own with these pictures. Smaller pictures are safer: a match with many weapons may run out of room.");
  return out;
}

// "My own 3D model..." for the desk or the cover. True: changed.
bool OwnModel(const char* what, std::wstring& file) {
  static const COMDLG_FILTERSPEC kModels[1] = {{L"3D models (*.fbx; *.obj)", L"*.fbx;*.obj"}};
  bool changed = false;
  ImGui::PushID(what);
  if (ImGui::Button("My own 3D model...", ImVec2(170 * g_scale, 0))) {
    const std::wstring f = PickFile(false, L"A 3D model for the announce table", kModels, 1);
    if (!f.empty()) file = f, changed = true;
  }
  ImGui::SameLine();
  if (file.empty()) {
    ImGui::TextDisabled("The %s has the game's shape.", what);
  } else {
    ImGui::TextUnformatted(FileName(file).c_str());
    ImGui::SameLine();
    if (ImGui::SmallButton("The game's shape")) file.clear(), changed = true;
  }
  ImGui::PopID();
  return changed;
}

bool Slots(const char* title, const std::vector<std::string>& names, std::map<std::string, Image>& pics, bool kept) {
  bool changed = false;
  ImGui::SeparatorText(title);
  for (const auto& name : names) {
    ImGui::PushID(name.c_str());
    const char* label = svrfmt::DeskPictureLabel(name);
    if (ImGui::Button("Picture...", ImVec2(110 * g_scale, 0))) {
      const std::wstring f = PickFile(false, L"A picture for the announce table", kPictureFilter, 1);
      Image img;
      if (!f.empty() && LoadPicture(f, img)) pics[name] = std::move(img), changed = true;
      else if (!f.empty()) Status("That picture can't be read.");
    }
    ImGui::SameLine();
    const auto it = pics.find(name);
    if (it != pics.end()) {
      ImGui::Text("%s: your picture (%d x %d)", *label ? label : name.c_str(), it->second.w, it->second.h);
      ImGui::SameLine();
      if (ImGui::SmallButton("The game's")) pics.erase(name), changed = true;
    } else {
      ImGui::TextDisabled("%s: %s", *label ? label : name.c_str(), kept ? "as in the opened mod" : "the game's");
    }
    ImGui::PopID();
  }
  return changed;
}

}  // namespace

void Reset() { g_s = State(), g_error.clear(), ++g_changes; }

bool Has() { return !g_s.desk_file.empty() || !g_s.lid_file.empty() || !g_s.desk.empty() || !g_s.lid.empty() || !g_s.kept_desk.empty() || !g_s.kept_lid.empty() || g_s.no_lid; }

// The manifest's lines (the same for a mod and a project).
std::string ManifestLines() {
  std::string s;
  if (!g_s.desk.empty() || !g_s.kept_desk.empty() || !g_s.desk_file.empty()) s += "announce_table_model=own\n";
  if (g_s.no_lid) s += "announce_lid_model=off\n";
  else if (!g_s.lid.empty() || !g_s.kept_lid.empty() || !g_s.lid_file.empty()) s += "announce_lid_model=own\n";
  return s;
}

// The mod's (and the project's) files. UI thread: the packs are made here.
void AddFiles(std::vector<ZipEntry>& files) {
  g_error.clear();
  if (Bytes p = Pack(false); !p.empty()) files.push_back({svrfmt::kDeskFile, std::move(p)});
  if (!g_s.no_lid)
    if (Bytes p = Pack(true); !p.empty()) files.push_back({svrfmt::kDeskLidFile, std::move(p)});
  if (!g_error.empty()) Log("announce table: " + g_error);
}

// An opened mod or project: its packs are kept as they came (a broken one is dropped with a line in the log: the game
// would put its own desk there anyway).
void Read(const ProjectIn& in) {
  Reset();
  g_s.no_lid = in.Get("announce_lid_model") == "off";
  for (bool lid : {false, true}) {
    const ZipEntry* e = in.Find(lid ? svrfmt::kDeskLidFile : svrfmt::kDeskFile);
    if (!e) continue;
    // (dropped only when it was really compared with the game's own and found wrong. With no game folder yet, or a
    // bgEtc.pac that can't be read, it is kept unchecked: saving must not lose the author's table, and the game checks
    // the file again itself - Main's review, 27 Dec)
    std::string why;
    if (!Stock() || svrfmt::DeskPackOk(e->data, lid ? g_stock.lid : g_stock.desk, &why)) (lid ? g_s.kept_lid : g_s.kept_desk) = e->data;
    else Log(std::string("announce table: the opened mod's own ") + (lid ? "cover" : "desk") + " is left out - " + why);
  }
}

// The section on the Arena page. True: something changed.
bool Draw() {
  // (test aid, for the section's look while it is switched off: SVR2011_TEST_OWN_DESK=1 shows it, open;
  // SVR2011_TEST_OWN_DESK_FILE / SVR2011_TEST_OWN_DESK_LID=<3D file> set an own model for the desk / the cover once)
  static const bool test = _wgetenv(L"SVR2011_TEST_OWN_DESK") != nullptr;
  if ((!kOwnDesk && !test) || g_game.empty()) return false;
  if (static bool once = test; once) {
    once = false;
    if (const wchar_t* f = _wgetenv(L"SVR2011_TEST_OWN_DESK_FILE")) g_s.desk_file = f, ++g_changes;
    if (const wchar_t* f = _wgetenv(L"SVR2011_TEST_OWN_DESK_LID")) g_s.lid_file = f, ++g_changes;
  }
  if (test) ImGui::SetNextItemOpen(true, ImGuiCond_Once);
  if (!ImGui::CollapsingHeader("Its own announce table")) return false;
  if (!Stock()) {
    ImGui::TextWrapped("The game's own announce table can't be read (%s).", g_stock_error.empty() ? "pac\\bg\\bgEtc.pac" : g_stock_error.c_str());
    return false;
  }
  bool changed = false;
  ImGui::TextWrapped("Your own pictures on the two desks beside the ring: a show's logo on the front, your own screens on the monitors. "
                     "Both desks look the same. The desk keeps the game's shape, breaks as the game's does and the moves through it stay.");
  changed |= OwnModel("desk", g_s.desk_file);
  if (g_s.desk_file.empty()) changed |= Slots("The desk's pictures", g_stock.desk_pictures, g_s.desk, !g_s.kept_desk.empty());
  bool lid = !g_s.no_lid;
  ImGui::SeparatorText("The cover with the monitors");
  if (ImGui::Checkbox("The desks have their cover and monitors", &lid)) g_s.no_lid = !lid, changed = true;
  if (lid) {
    changed |= OwnModel("cover", g_s.lid_file);
    if (g_s.lid_file.empty()) changed |= Slots("Its pictures", g_stock.lid_pictures, g_s.lid, !g_s.kept_lid.empty());
  }
  if (!g_s.desk_file.empty() || !g_s.lid_file.empty()) {
    if (ImGui::Checkbox("Make my model as wide, high and deep as the game's", &g_s.stretch)) changed = true;
    if (ImGui::Checkbox("Reduce my model's detail to near the game's", &g_s.reduce)) changed = true;
    Hint("A model with far more detail than the game's own desk takes more of the room all weapons of a match share. On: it is cut to about "
         "one and a half times the game's detail, keeping its shape and pictures. Off: as your file has it.");
    // (said beforehand, with the numbers: the model is made once here when it or the choice changes - Main, 28 Dec)
    if (changed) ++g_changes;
    if (g_checked != g_changes) {
      g_checked = g_changes;
      g_error.clear();
      for (bool part : {false, true}) g_note[part].clear(), g_size[part].clear();
      if (!g_s.desk_file.empty()) Pack(false);
      if (!g_s.lid_file.empty() && !g_s.no_lid) Pack(true);
    }
    for (bool part : {false, true})
      for (const std::string* t : {&g_size[part], &g_note[part]})
        if (!t->empty()) {
          ImGui::PushStyleColor(ImGuiCol_Text, kWarn);
          ImGui::TextWrapped("%s", t->c_str());
          ImGui::PopStyleColor();
        }
    ImGui::TextWrapped("The game goes by its own desk's size and shape: where a superstar lies on it, where it breaks, how the cover comes off. "
                       "Your model is laid over the game's and comes apart along the same lines. A model of another size or shape "
                       "looks wrong when it is used: people lie in the air or inside it.");
  }
  ImGui::TextDisabled("The monitors show a still picture: they can't play the titantron.");
  if (Has() && ImGui::Button("All as the game's")) Reset(), changed = true;
  if (!g_error.empty()) {
    ImGui::PushStyleColor(ImGuiCol_Text, kWarn);
    ImGui::TextWrapped("%s", g_error.c_str());
    ImGui::PopStyleColor();
  }
  return changed;
}

}  // namespace arena_desk
}  // namespace mm
