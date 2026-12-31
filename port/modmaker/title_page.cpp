// Championship titles page (the game: title_mods.cpp, title_new.cpp, docs/TITLE_MODS.md): one of the game's titles
// with a new name, new pictures and a new look for its belt - or a new title beside the game's (new=1: its name, its
// brand and class in Universe, a first champion, its picture and its belt: one of the game's with your pictures, in a
// band of its own - svrfmt/belt_copy.h - or another game's). The mod (manifest.txt type=title) is made by
// tools/title_port.py; it installs into <game>\Mods\Titles\<id>.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>

#include "disc_list.h"
#include "svrfmt/belt_copy.h"
#include "app.h"
#include "belt_model.h"
#include "json.h"
#include "mod_check.h"
#include "tool_run.h"

namespace mm {
namespace title_page {

using namespace svrfmt;

namespace {

struct TitlePack {
  std::string key;  // IC, US, ... (title_port titles)
  char name[120] = "", champion[120] = "", author[64] = "", version[16] = "1.0";
  std::wstring art, picture;
  std::map<std::string, std::wstring> belt;  // belt texture -> picture
  std::vector<ZipEntry> extra;               // an opened mod's other files (a belt model's pack.txt ...): kept
  // the belt model from another game (suggestion 5ee174; title_port --belt-from: its pac/evt/_EvtObj.pac entries for
  // this title, added by the move packs): "" this game's own, svr2008 / svr2009 / svr2010 - the disc set in My game discs
  std::string belt_from;
  // a new title (new=1)
  bool is_new = false;
  char short_name[64] = "";
  bool tag = false;
  int brand = 0;            // kBrands
  int counts = 1;           // kCounts: its rank class in Universe (like=)
  std::string base = "US";  // belt=: the game's belt it is (or, with belt_from, the other game's belt of that title)
  std::wstring title_picture;
  std::string first;        // champion_id=: "" none, an id, or m:<superstar mod folder>; a tag title "a,b" only
  // an opened new title's belt_band= / belt_ids= (its own belt in `extra`, belt/ + pack.txt): carried into the new
  // manifest when the belt isn't made again here (a mod opened with no .mm_project.txt, or a damaged one)
  std::string kept_band, kept_ids;
  std::string kept_which;    // (Which() of the opened mod: whose belt `extra`'s is)
  // the belt's own shape, from Blender (belt_model.h): SOBJ id -> entry, under the game's ids; it counts while the title
  // and belt it was made for are the ones picked (Which())
  BeltEntries model;
  std::string model_for;
};
const char* const kBrands[] = {"RAW", "SmackDown", "Both brands", "Not in Universe"};
const char* const kBrandKeys[] = {"raw", "smackdown", "both", ""};
const char* const kCounts[] = {"World title", "Mid-card title", "Women's title", "Tag team title"};
const char* const kCountKeys[] = {"WWE", "IC", "WOMENS", "UNIFIED_TAG"};
// The games whose belts port as they are (the same SOBJ entries as 2011's).
const char* const kBeltGames[][2] = {{"svr2010", "SvR 2010"}, {"svr2009", "SvR 2009"}, {"svr2008", "SvR 2008"}};
bool HasPortedBelt(const std::vector<ZipEntry>& files) {
  for (const auto& e : files)
    if (e.name.rfind("belt/", 0) == 0) return true;
  return false;
}
TitlePack g_p;

Json g_titles;               // title_port titles
bool g_titles_asked = false;
std::string g_titles_error;
bool g_stock_asked = false;  // the belts' stock textures as PNGs (for the thumbnails)
std::map<std::wstring, Picture> g_thumbs;

// --title-test <file>: lines title= name= champion= art= picture= set=<texture>=<picture> (a new title: new=1 short= tag=
// brand=<0-3> counts=<0-3> base=<key> title_picture= first=; belt_export=<folder>, belt_import=<folder>: the belt to FBX and
// back); --test-title-save <file>
// (.svrmod, or "install": into the game folder): made once, then the Mod Maker closes.
std::wstring g_test_spec, g_test_save;

fs::path WorkDir(const char* sub) {
  std::error_code ec;
  const fs::path d = fs::temp_directory_path(ec) / L"SvR2011 Mod Maker titles" / sub;
  fs::create_directories(d, ec);
  return d;
}
fs::path StockDir() { return WorkDir("stock"); }

const Json* TitleRow(const std::string& key) {
  for (const auto& t : g_titles.items)
    if (t["key"].Str() == key) return &t;
  return nullptr;
}

// Whose belt it is now, and its shape from Blender (empty: none for this belt).
std::string Which() { return (g_p.is_new ? "new " + g_p.base : g_p.key) + (g_p.belt_from.empty() ? "" : " " + g_p.belt_from); }
const BeltEntries& Shape() {
  static const BeltEntries none;
  return g_p.model_for == Which() ? g_p.model : none;
}
void SetShape(BeltEntries m) { g_p.model = std::move(m), g_p.model_for = Which(); }
belt_model::Source BeltSource() {
  belt_model::Source s;
  s.key = g_p.is_new ? g_p.base : g_p.key;
  if (const Json* row = TitleRow(s.key))
    for (const auto& v : (*row)["sobj"].items) s.ids.push_back(uint32_t(v.n));
  if (g_p.kept_which == Which()) {
    for (const auto& e : g_p.extra)
      if (e.name.rfind("belt/", 0) == 0) s.carried.push_back(e);
    if (g_p.is_new) s.band = std::atoi(g_p.kept_band.c_str());
  }
  s.carried_only = !g_p.belt_from.empty();
  return s;
}
void DrawShape() {
  const Json* row = TitleRow(g_p.is_new ? g_p.base : g_p.key);
  if (!row || (*row)["sobj"].items.empty()) return;
  if (!g_p.belt_from.empty() && Shape().empty() && !(g_p.kept_which == Which() && HasPortedBelt(g_p.extra))) {
    ImGui::TextDisabled("To reshape that game's belt in Blender: save the mod, open it here, then export the belt.");
    return;
  }
  belt_model::Draw(Which(), BeltSource, Shape(), SetShape);
  // (true with the game's pickup switch on or off: the mod carries belt/pickup.bin since 92f08a7e, a game that doesn't read it shows its own)
  ImGui::PushTextWrapPos(0);
  ImGui::TextDisabled("The belt picked up in a match is a smaller model of its own: the mod carries one made from the folded shape. A game version that "
                      "doesn't read it yet shows the game's belt there.");
  ImGui::PopTextWrapPos();
}

void AskTitles() {
  if (g_titles_asked || Busy() || PythonExe().empty() || ToolsDir().empty()) return;
  g_titles_asked = true;
  RunToolJson(L"title_port.py", {L"titles"}, [](int code, const std::string& out) {
    Json j;
    if (code == 0 && ParseJson(out, j) && j.type == Json::Type::kArray) g_titles = std::move(j);
    else g_titles_error = "The titles' list could not be read (see the log).";
  });
}

void AskStock() {  // (once g_titles is there; only thumbnails: without them the page works the same)
  if (g_stock_asked || Busy() || g_titles.items.empty() || g_game.empty()) return;
  g_stock_asked = true;
  RunToolJson(L"belt_port.py", {L"list", L"--game", L"svr2011", L"--src", g_game, L"--pictures", StockDir().wstring()},
              [](int code, const std::string&) {
                if (code != 0) Log("titles: the belts' stock pictures could not be read (exit " + std::to_string(code) + ")");
                g_thumbs.clear();
              });
}

Picture& Thumb(const std::wstring& file) {
  auto it = g_thumbs.find(file);
  if (it != g_thumbs.end()) return it->second;
  Picture& p = g_thumbs[file];
  std::error_code ec;
  Image img;
  if (!file.empty() && fs::exists(file, ec) && LoadPicture(file, img)) p.Set(std::move(img));
  return p;
}

void DrawThumb(const std::wstring& file, float w, float h) {
  ImGui::BeginGroup();  // (Picture::Draw ends on a new line: a following SameLine starts at the picture's top)
  Picture& p = Thumb(file);
  if (p.Empty()) {
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddRect(at, ImVec2(at.x + w, at.y + h), ImGui::GetColorU32(ImGuiCol_Border));
    ImGui::Dummy(ImVec2(w, h));
  } else {
    p.Draw(w, h);
  }
  ImGui::EndGroup();
}

// The name without its "ship", as the game does (title_mods.cpp): what the holder is called without champion=.
std::string DefaultChampion() {
  const std::string n = g_p.name;
  if (n.empty()) return {};
  const std::string up = Upper(n);
  return up.size() > 4 && up.compare(up.size() - 4, 4, "SHIP") == 0 ? n.substr(0, n.size() - 4) : n + " Champion";
}

std::string PackId() {
  if (g_p.is_new) return IdFrom(std::string(g_p.name[0] ? g_p.name : "new_title"), "new_title");
  return IdFrom(std::string(g_p.name[0] ? g_p.name : "title") + "_" + g_p.key, "title");
}

void PickInto(std::wstring& into, const wchar_t* title) {
  const std::wstring f = PickFile(false, title, kPictureFilter, 1);
  if (f.empty()) return;
  into = f;
  Touch();
}

// A picture row: the thumbnail, Choose / Clear.
void PictureRow(const char* id, std::wstring& file, const wchar_t* dialog, float w, float h) {
  ImGui::PushID(id);
  DrawThumb(file, w, h);
  ImGui::SameLine();
  ImGui::BeginGroup();
  if (ImGui::Button("Choose...", ImVec2(110 * g_scale, 0))) PickInto(file, dialog);
  if (!file.empty()) {
    if (ImGui::SmallButton("Clear")) file.clear(), Touch();
    ImGui::TextDisabled("%s", Utf8(fs::path(file).filename().wstring()).c_str());
  }
  ImGui::EndGroup();
  ImGui::PopID();
}

// A belt texture's part, in words (the game's names: <id>_01 the front plate, _02 the side plates and the strap's
// pieces, _03 the centre; nameplate_b the name plate; a name ending in B the relief of the one without it - a normal map,
// blue - and in s its shine). "" for one not known.
bool IsRelief(const std::string& n) { return n.size() > 2 && (n.back() == 'B' || n.back() == 'b'); }
bool IsShine(const std::string& n) { return n.size() > 4 && n.back() == 's' && std::isdigit(uint8_t(n[n.size() - 2])); }
std::string PartName(const std::string& n) {
  std::string l = n;
  for (char& c : l) c = char(std::tolower(uint8_t(c)));
  const std::string base = IsRelief(n) || IsShine(n) ? l.substr(0, l.size() - 1) : l;
  std::string part = l.find("nameplate") != std::string::npos ? "Name plate" : base.ends_with("_01") || base.find("world") != std::string::npos ? "Front plate"
                     : base.ends_with("_02") ? "Side plates and strap" : base.ends_with("_03") ? "Centre" : "Other part";
  if (IsRelief(n)) part += " - relief";
  if (IsShine(n)) part += " - shine";
  return part;
}
// A flat relief (the normal map pointing straight out: 128, 128, 255) in place of the game's, so an old plate's
// shapes don't show through a new picture.
const wchar_t kFlat[] = L"<flat>";
bool BeltPicture(const std::wstring& file, Image& out) {
  if (file == kFlat) {
    out.w = out.h = 4;
    out.rgba.assign(64, 0);
    for (size_t i = 0; i < 64; i += 4) out.rgba[i] = 128, out.rgba[i + 1] = 128, out.rgba[i + 2] = 255, out.rgba[i + 3] = 255;
    return true;
  }
  return LoadPicture(file, out);
}

// The new title's picture as the game shows it: in its art box (Championship Scramble's, 150 x 54 at the game's 640
// wide), the largest rect of its shape in the box's right 85%, against the right edge (title_new.cpp FitInBox).
void DrawInGameBox(const std::wstring& file, float scale) {
  const float bw = 300 * scale, bh = 108 * scale;
  const ImVec2 at = ImGui::GetCursorScreenPos();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->AddRectFilled(at, ImVec2(at.x + bw, at.y + bh), IM_COL32(18, 18, 22, 255));
  dl->AddRect(at, ImVec2(at.x + bw, at.y + bh), ImGui::GetColorU32(ImGuiCol_Border));
  // (the screen's heading runs over the box's left 12% - Championship Scramble's - which the picture leaves clear)
  dl->AddRectFilled(at, ImVec2(at.x + bw * 0.12f, at.y + bh), IM_COL32(40, 40, 48, 255));
  Picture& p = Thumb(file);
  if (!p.Empty()) {
    const float room = bw * 0.85f, aspect = float(p.image.w) / float(std::max(1, p.image.h));
    float w = room, h = bh;
    if (w / h > aspect) w = h * aspect; else h = w / aspect;
    const ImVec2 a(at.x + bw - w, at.y + (bh - h) / 2);
    dl->AddImage(p.Id(), a, ImVec2(a.x + w, a.y + h));
  }
  ImGui::Dummy(ImVec2(bw, bh));
}

void ProblemsNew(std::vector<Problem>& p) {
  if (!g_p.name[0]) p.push_back(Error("Give the new title a name."));
  if (!g_p.title_picture.empty()) {
    const Picture& pic = Thumb(g_p.title_picture);
    if (pic.Empty()) p.push_back(Warning("The title's picture can't be read: the title shows no picture."));
    else if (pic.image.w < 128) p.push_back(Warning("The title's picture is small (" + std::to_string(pic.image.w) + " wide): it may look blurred."));
  }
  if (!g_p.belt_from.empty() && Shape().empty() && disc_list::PathFor(g_p.belt_from).empty() && !HasPortedBelt(g_p.extra))
    p.push_back(Error("The belt from " + g_p.belt_from + " needs that game's disc.", "Add it on My game discs."));
  if ((g_p.belt_from.empty() && !g_p.belt.empty()) || !Shape().empty()) {
    p.push_back(Warning("A belt look of its own: up to three titles with their own belt fit in the game; more show the game's belt.").Note());
    std::error_code ec;
    if (!fs::exists(fs::path(g_game) / L"pac" / L"evt" / L"evtobj.pac", ec))
      p.push_back(Error("The belt's own look needs the game's pac\\evt\\evtobj.pac (the game folder on My game)."));
  }
  p.push_back(Warning("New titles need the game's 2.3.0 or newer: older ones leave the mod out.").Note());
}

void Problems(std::vector<Problem>& p) {
  if (g_p.is_new) {
    ProblemsNew(p);
    return;
  }
  if (g_p.key.empty()) {
    p.push_back(Error("Pick the title to replace."));
    return;
  }
  if (!g_p.name[0] && g_p.art.empty() && g_p.picture.empty() && g_p.belt.empty() && g_p.belt_from.empty() && Shape().empty())
    p.push_back(Error("Nothing to replace yet: give the title a new name, a picture, a belt texture, another game's belt or a shape from Blender."));
  if (!g_p.belt_from.empty()) {
    if (Shape().empty() && disc_list::PathFor(g_p.belt_from).empty() && !HasPortedBelt(g_p.extra))
      p.push_back(Error("The belt from " + g_p.belt_from + " needs that game's disc.", "Add it on My game discs."));
    if (!g_p.belt.empty())
      p.push_back(Warning("The other game's belt brings its own textures: the belt textures picked below are left out."));
  }
  const Json* t = TitleRow(g_p.key);
  if (!t) return;
  if (!g_p.picture.empty() && !(*t)["pictures"].items.empty()) {
    const Json& s = (*t)["pictures"].items[0];
    const Picture& pic = Thumb(g_p.picture);
    const int w = int(s["width"].n), h = int(s["height"].n);
    if (!pic.Empty() && w && h && pic.image.w * h != pic.image.h * w)
      p.push_back(Warning("The belt picture is " + std::to_string(pic.image.w) + " x " + std::to_string(pic.image.h) + "; the game's is " +
                              std::to_string(w) + " x " + std::to_string(h) + ", so it will look stretched.",
                          "Use a picture of the same shape."));
  }
  for (const auto& b : (*t)["belt"].items)
    if (b["shared"].b && g_p.belt.count(b["name"].Str()))
      p.push_back(Warning("The belt texture " + b["name"].Str() + " is used by other titles' belts too: they change with it."));
}

// title_port make into a work folder, its files handed on (UI thread).
void Build(std::function<void(std::vector<ZipEntry>)> done) {
  if (!ConvertersReady()) return;
  std::error_code ec;
  const fs::path out = WorkDir("build");
  fs::remove_all(out, ec);
  fs::create_directories(out, ec);
  const std::string made = MadeWith();
  const size_t eq = made.find('=');
  std::vector<std::wstring> args = {L"make", L"--out", out.wstring(), L"--id", Wide(PackId()),
                                    L"--made-with", Wide(made.substr(eq + 1, made.find('\n') - eq - 1))};
  if (!g_p.is_new) args.insert(args.begin() + 1, {L"--title", Wide(g_p.key)});
  const auto add = [&](const wchar_t* flag, const std::wstring& v) {
    if (!v.empty()) args.push_back(flag), args.push_back(v);
  };
  add(L"--name", Wide(g_p.name));
  add(L"--champion", Wide(g_p.champion));
  add(L"--author", Wide(g_p.author));
  add(L"--version", Wide(g_p.version));
  if (g_p.is_new) {
    args.push_back(L"--new");
    add(L"--short", Wide(g_p.short_name));
    add(L"--belt", Wide(g_p.base));
    add(L"--like", Wide(g_p.tag ? "UNIFIED_TAG" : kCountKeys[g_p.counts]));
    add(L"--brand", Wide(kBrandKeys[g_p.brand]));
    if (g_p.tag) args.push_back(L"--tag");
    add(L"--art", g_p.title_picture);
    // (a tag title: the game seeds a pair only, "a,b" - the page offers no pair, so the game picks the team in Universe)
    if (!g_p.tag || g_p.first.find(',') != std::string::npos) add(L"--champion-id", Wide(g_p.first));
    if (!g_p.belt_from.empty() && Shape().empty()) add(L"--belt-title", Wide(g_p.base)), add(L"--svrmod-exe", SvrmodExe());  // (its copier)
  } else {
    add(L"--art", g_p.art);
    add(L"--picture", g_p.picture);
  }
  // (a shape from Blender holds the whole belt: nothing ported again)
  const bool shaped = !Shape().empty();
  if (shaped && !g_p.is_new) args.push_back(L"--own-belt");
  // (another game's belt: ported from its disc now - an opened mod's ported files are used again without the disc)
  const std::wstring belt_disc = g_p.belt_from.empty() || shaped ? std::wstring() : disc_list::PathFor(g_p.belt_from);
  if (!belt_disc.empty()) add(L"--belt-from", Wide(g_p.belt_from)), add(L"--belt-src", belt_disc);
  else if (!g_p.is_new)
    for (const auto& [tex, pic] : g_p.belt) add(L"--set", Wide(tex) + L"=" + pic);
  if (!g_p.belt_from.empty() && !shaped && belt_disc.empty() && !HasPortedBelt(g_p.extra)) {
    Status("The belt from " + g_p.belt_from + " needs that game's disc: add it on My game discs.");
    return;
  }
  const std::string project = ModProjectText(PageId::kTitle);
  std::vector<ZipEntry> extra;
  for (const auto& e : g_p.extra)  // (a new port brings pack.txt and belt/ again)
    if (belt_disc.empty() || (e.name != "pack.txt" && e.name.rfind("belt/", 0) != 0)) extra.push_back(e);
  // (a new title on the game's belt with your pictures: that belt's entries copied to a band of its own here, with your
  // pictures in them - the game gives the band out again at start if another title has it)
  std::vector<ZipEntry> own;
  std::string own_lines;
  if (shaped || (g_p.is_new && g_p.belt_from.empty() && !g_p.belt.empty())) {
    BeltEntries blobs;
    std::set<uint32_t> mine;
    std::string err;
    if (!belt_model::Entries(BeltSource(), Shape(), blobs, &mine, err)) {
      Status("The belt's own look: " + err);
      return;
    }
    if (!g_p.is_new)  // (one of the game's titles: only the shapes that aren't the game's, under its ids)
      std::erase_if(blobs, [&](const auto& b) { return !mine.count(b.first); });
    uint32_t sum = 0;
    for (char c : PackId()) sum += uint8_t(c);
    const int band = 7 + int(sum % 3);
    std::map<std::string, Image> pictures;
    if (g_p.belt_from.empty())
      for (const auto& [tex, file] : g_p.belt) {
        Image img;
        if (BeltPicture(file, img)) pictures[tex] = std::move(img);
      }
    const auto rename = g_p.is_new ? BeltRenames(blobs, band) : std::map<std::string, std::string>();
    const auto encode = [](const Image& img, int w, int h, DxtFormat f) {
      return DdsEncode(Resize(img, w, h), f == DxtFormat::kDxt1 ? DxtFormat::kDxt1 : DxtFormat::kDxt5);
    };
    std::string pack, said;
    BeltEntries finished;
    for (const auto& [id, blob] : blobs) {
      Bytes copy;
      if (!BeltEntryCopy(blob, rename, pictures, encode, copy)) continue;
      const std::string to = std::to_string(g_p.is_new ? BeltIdInBand(id, band) : id);
      finished[id] = copy;
      own.push_back({"belt/" + to + ".bin", std::move(copy)});
      pack += "pacentry evt\\evtobj.pac SOBJ " + to + " belt/" + to + ".bin\n";
      said += (said.empty() ? "" : ",") + to;
    }
    if (own.empty()) {
      Status("The belt's entries weren't found in evtobj.pac: the title would show the game's belt.");
      return;
    }
    own.push_back({"pack.txt", Bytes(pack.begin(), pack.end())});
    // (the one picked up in a match, from the folded shape: no folded one of its own, none of these either)
    Bytes pick;
    std::string why;
    if (BeltPickup(finished, pick, why)) own.push_back({"belt/pickup.bin", std::move(pick)});
    else Log("titles: the belt picked up in a match stays the game's: " + why);
    if (g_p.is_new) own_lines = "belt_band=" + std::to_string(band) + "\nbelt_ids=" + said + "\n";
  }
  // (no belt made here, but an opened mod's own belt carried in extra: its band and ids with it - else the game would
  // not know the band and the belt would be lost)
  if (own.empty() && g_p.is_new && !g_p.kept_band.empty() &&
      std::any_of(extra.begin(), extra.end(), [](const ZipEntry& e) { return e.name.rfind("belt/", 0) == 0; }))
    own_lines = "belt_band=" + g_p.kept_band + (g_p.kept_ids.empty() ? std::string() : "\nbelt_ids=" + g_p.kept_ids) + "\n";
  RunToolJson(L"title_port.py", args, [done, project, extra, own, own_lines](int code, const std::string& text) {
    Json j;
    ParseJson(text, j);
    if (code != 0 || !j["ok"].b) {
      Status("The title mod could not be made: " + (j["error"].Str().empty() ? std::string("see the log") : j["error"].Str()));
      return;
    }
    std::vector<ZipEntry> files;
    const fs::path mod = Wide(j["out"].Str());
    std::error_code ec2;
    for (fs::recursive_directory_iterator it(mod, ec2), end; it != end && !ec2; it.increment(ec2)) {
      if (!it->is_regular_file(ec2)) continue;
      Bytes d;
      if (!ReadFile(PathStr(it->path()), d)) {
        Status("The title mod could not be read back from " + PathStr(it->path()));
        return;
      }
      files.push_back({Utf8(fs::relative(it->path(), mod, ec2).generic_wstring()), std::move(d)});
    }
    for (const auto& e : extra)  // (a new copy of the own belt replaces an opened mod's)
      if (own.empty() || (e.name != "pack.txt" && e.name.rfind("belt/", 0) != 0)) files.push_back(e);
    if (!own_lines.empty())
      for (auto& f : files)
        if (f.name == "manifest.txt" && std::string(f.data.begin(), f.data.end()).find("\nbelt_band=") == std::string::npos) {
          if (!f.data.empty() && f.data.back() != '\n') f.data.push_back('\n');
          f.data.insert(f.data.end(), own_lines.begin(), own_lines.end());
        }
    for (const auto& o : own) files.push_back(o);
    AddModProject(files, project);
    for (const auto& w : j["warnings"].items) Log("titles: " + w.Str());
    done(std::move(files));
  });
}

void SavePack() {
  const std::wstring f = PickFile(true, L"Save the title mod", kModFilter, 1, L"svrmod", (Wide(PackId()) + L".svrmod").c_str());
  if (f.empty()) return;
  Build([f](std::vector<ZipEntry> files) {
    if (WriteFile(Utf8(f), ZipWrite(files))) Status("Saved " + Utf8(f) + " (add it in the launcher's Mods tab with +).");
    else Status("The title mod could not be written.");
  });
}

void InstallFiles(const std::vector<ZipEntry>& files, const std::string& id) {
  const fs::path dir = fs::path(g_game) / L"Mods" / L"Titles" / fs::u8path(id);
  std::string why;
  if (!InstallModFiles(dir, files, &why)) {
    Status("Not installed: " + why);
    return;
  }
  Status(std::string(g_p.is_new ? "Installed: the new title is in the game" : "Installed: the game shows the title's new name, belt and pictures") +
         " from the next game start (" + PathStr(dir) + ")." + InstallReport("Titles", dir));
}

void InstallPack() {
  const std::string id = PackId();
  Build([id](std::vector<ZipEntry> files) { InstallFiles(files, id); });
}

void TestRun() {
  if (g_test_spec.empty() || g_titles.items.empty() || Busy()) return;
  Bytes d;
  const std::wstring spec = g_test_spec;
  g_test_spec.clear();
  if (!ReadFile(Utf8(spec), d)) {
    Log("test: no title spec");
    PostMessageW(g_wnd, WM_CLOSE, 0, 0);
    return;
  }
  const std::string s(d.begin(), d.end());
  std::wstring shape_out, shape_in;
  for (size_t at = 0; at < s.size();) {
    size_t e = s.find('\n', at);
    if (e == std::string::npos) e = s.size();
    std::string line = s.substr(at, e - at);
    at = e + 1;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
    if (k == "title") g_p.key = v;
    else if (k == "name") std::snprintf(g_p.name, sizeof g_p.name, "%s", v.c_str());
    else if (k == "champion") std::snprintf(g_p.champion, sizeof g_p.champion, "%s", v.c_str());
    else if (k == "art") g_p.art = Wide(v);
    else if (k == "picture") g_p.picture = Wide(v);
    else if (k == "set" && v.find('=') != std::string::npos) g_p.belt[v.substr(0, v.find('='))] = Wide(v.substr(v.find('=') + 1));
    else if (k == "belt_from") g_p.belt_from = v;
    else if (k == "new") g_p.is_new = v == "1";
    else if (k == "short") std::snprintf(g_p.short_name, sizeof g_p.short_name, "%s", v.c_str());
    else if (k == "tag") g_p.tag = v == "1";
    else if (k == "brand") g_p.brand = std::clamp(std::atoi(v.c_str()), 0, 3);
    else if (k == "counts") g_p.counts = std::clamp(std::atoi(v.c_str()), 0, 3);
    else if (k == "base") g_p.base = v;
    else if (k == "title_picture") g_p.title_picture = Wide(v);
    else if (k == "first") g_p.first = v;
    else if (k == "belt_export") shape_out = Wide(v);  // (a folder: the belt's FBX and pictures)
    else if (k == "belt_import") shape_in = Wide(v);   // (... back)
  }
  if (!shape_out.empty()) belt_model::Export(BeltSource(), Shape(), shape_out);
  if (!shape_in.empty()) {
    BeltEntries m = Shape();
    if (belt_model::Import(Which(), BeltSource(), m, shape_in, true)) SetShape(std::move(m));
    Log("test: belt shape, " + std::to_string(Shape().size()) + " models");
  }
  Touch();
  if (g_test_save.empty()) return;  // (only filled in: for a shot of the page)
  const std::wstring save = g_test_save;
  g_test_save.clear();
  const std::string id = PackId();
  Build([save, id](std::vector<ZipEntry> files) {
    if (save == L"install") InstallFiles(files, id);
    else if (WriteFile(Utf8(save), ZipWrite(files))) Log("test: saved " + Utf8(save));
    PostMessageW(g_wnd, WM_CLOSE, 0, 0);
  });
}

// Who first holds it (champion_id=): nobody, an installed superstar mod (by its folder: another player without it
// gets the title vacant) or one of the game's superstars.
std::vector<std::pair<std::string, std::string>> g_mod_stars;  // (folder, name)
double g_mod_stars_time = -100;
void FirstChampionCombo() {
  if (ImGui::GetTime() - g_mod_stars_time > 3) {
    g_mod_stars_time = ImGui::GetTime();
    g_mod_stars.clear();
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(fs::path(g_game) / L"Mods" / L"Superstars", ec)) {
      Bytes man;
      if (!e.is_directory(ec) || !ReadFile(PathStr(e.path() / L"manifest.txt"), man)) continue;
      const std::string n = Value(std::string(man.begin(), man.end()), "name");
      g_mod_stars.emplace_back(Utf8(e.path().filename().wstring()), n.empty() ? Utf8(e.path().filename().wstring()) : n);
    }
  }
  std::string shown = "Nobody yet (the game picks one in Universe)";
  if (g_p.first.rfind("m:", 0) == 0) {
    shown = g_p.first.substr(2) + " (a superstar mod)";
    for (const auto& [f, n] : g_mod_stars)
      if (f == g_p.first.substr(2)) shown = n + " (a superstar mod)";
  } else if (!g_p.first.empty()) {
    const StarInfo* s = StarById(std::atoi(g_p.first.c_str()));
    shown = s ? s->name : "superstar " + g_p.first;
  }
  ImGui::SetNextItemWidth(320 * g_scale);
  if (ImGui::BeginCombo("First champion", shown.c_str())) {
    if (ImGui::Selectable("Nobody yet (the game picks one in Universe)", g_p.first.empty())) g_p.first.clear(), Touch();
    if (!g_mod_stars.empty()) ImGui::SeparatorText("Superstar mods");
    for (const auto& [f, n] : g_mod_stars)
      if (ImGui::Selectable((n + "##m" + f).c_str(), g_p.first == "m:" + f)) g_p.first = "m:" + f, Touch();
    ImGui::SeparatorText("The game's superstars");
    for (const auto& s : Stars())
      if (ImGui::Selectable((s.name + "##s" + std::to_string(s.id)).c_str(), g_p.first == std::to_string(s.id)))
        g_p.first = std::to_string(s.id), Touch();
    ImGui::EndCombo();
  }
  Hint("Holds the title from the first start with the mod, until it changes hands. A superstar mod the player doesn't "
       "have leaves the title vacant.");
}

void DrawNew() {
  TextField("Name", g_p.name, sizeof g_p.name, "SvR PC Championship");
  Hint("The title's name wherever the game writes it.");
  TextField("Short name", g_p.short_name, sizeof g_p.short_name, "SVR PC");
  Hint("For the entrance's banner (\"... CHAMPION\"). Empty: the holder's name less \"Champion\".");
  const std::string def = DefaultChampion();
  TextField("The holder is called", g_p.champion, sizeof g_p.champion, def.empty() ? "(the name without its \"ship\")" : def.c_str());
  Hint("\"... CHAMPION\" on the Universe rankings.");
  TextField("Author (optional)", g_p.author, sizeof g_p.author);
  TextField("Version (optional)", g_p.version, sizeof g_p.version, "1.0");
  ImGui::SeparatorText("In the game");
  if (ImGui::RadioButton("Singles", !g_p.tag)) g_p.tag = false, Touch();
  ImGui::SameLine();
  if (ImGui::RadioButton("Tag team", g_p.tag)) g_p.tag = true, Touch();
  ImGui::SetNextItemWidth(220 * g_scale);
  if (ImGui::Combo("Universe", &g_p.brand, kBrands, 4)) Touch();
  Hint("The brand whose shows book it and whose rankings list it. Not in Universe: only in exhibition matches.");
  ImGui::BeginDisabled(g_p.tag);
  int counts = g_p.tag ? 3 : g_p.counts;
  ImGui::SetNextItemWidth(220 * g_scale);
  if (ImGui::Combo("Counts as", &counts, kCounts, 3)) g_p.counts = counts, Touch();
  ImGui::EndDisabled();
  Hint("The ranking it counts in, and who can hold it (a women's title: the women).");
  if (g_p.tag) {
    ImGui::TextDisabled("First champions: the game picks the team in Universe.");
    Hint("A tag title starts with the best team of its brand in Universe; after that, whoever wins it.");
  } else {
    FirstChampionCombo();
  }
  ImGui::SeparatorText("Its picture");
  ImGui::TextWrapped("Beside the holder on Championship Scramble, the Universe rankings and a title match's card. A wide belt "
                     "picture on a see-through background looks best.");
  DrawInGameBox(g_p.title_picture, g_scale);
  ImGui::SameLine();
  ImGui::BeginGroup();
  if (ImGui::Button("Choose...", ImVec2(110 * g_scale, 0))) PickInto(g_p.title_picture, L"The title's picture");
  if (!g_p.title_picture.empty()) {
    if (ImGui::SmallButton("Clear")) g_p.title_picture.clear(), Touch();
    ImGui::TextDisabled("%s", Utf8(fs::path(g_p.title_picture).filename().wstring()).c_str());
  }
  ImGui::EndGroup();
  ImGui::SeparatorText("The belt");
  {
    std::string shown = "This game's belts";
    for (const auto& g : kBeltGames)
      if (g_p.belt_from == g[0]) shown = std::string(g[1]) + "'s belts";
    ImGui::SetNextItemWidth(260 * g_scale);
    if (ImGui::BeginCombo("From", shown.c_str())) {
      if (ImGui::Selectable("This game's belts", g_p.belt_from.empty())) g_p.belt_from.clear(), Touch();
      for (const auto& g : kBeltGames) {
        const bool have = !disc_list::PathFor(g[0]).empty();
        ImGui::BeginDisabled(!have);
        if (ImGui::Selectable((std::string(g[1]) + "'s belts" + (have ? "" : " (add the disc on My game discs)")).c_str(), g_p.belt_from == g[0]))
          g_p.belt_from = g[0], g_p.belt.clear(), Touch();
        ImGui::EndDisabled();
      }
      ImGui::EndCombo();
    }
    const Json* row = TitleRow(g_p.base);
    ImGui::SetNextItemWidth(260 * g_scale);
    if (ImGui::BeginCombo("Belt", row ? (*row)["name"].Str().c_str() : g_p.base.c_str())) {
      for (const auto& t : g_titles.items) {
        if (t["sobj"].items.empty()) continue;  // (WCW: no belt of its own)
        const std::string k = t["key"].Str();
        if (ImGui::Selectable(t["name"].Str().c_str(), k == g_p.base) && k != g_p.base) g_p.base = k, g_p.belt.clear(), Touch();
      }
      ImGui::EndCombo();
    }
    Hint("The belt the holder wears and carries in entrances, celebrations and cut scenes.");
  }
  const Json* row = TitleRow(g_p.base);
  if (!g_p.belt_from.empty()) {
    ImGui::TextDisabled("That game's belt, with its own model and textures, from your disc when the mod is made.");
    ImGui::TextWrapped("SvR 2008, 2009 and 2010 have no entrance belt of their own: in entrances the champion carries this "
                       "game's %s belt, the ported one everywhere else.", row ? (*row)["name"].Str().c_str() : g_p.base.c_str());
  } else if (row) {
    ImGui::TextWrapped("Your pictures on it (optional): the title gets a copy of the belt with them - the game's own belt "
                       "stays as it is. Left: the game's picture, right: yours, at the same shape.");
    const float t = 96 * g_scale;
    std::set<std::string> names;
    for (const auto& b : (*row)["belt"].items) names.insert(b["name"].Str());
    const auto part_row = [&](const Json& b) {
      const std::string n = b["name"].Str();
      ImGui::PushID(n.c_str());
      DrawThumb((StockDir() / fs::u8path(g_p.base) / fs::u8path(n + ".png")).wstring(), t, t);
      ImGui::SameLine();
      auto it = g_p.belt.find(n);
      std::wstring file = it == g_p.belt.end() ? std::wstring() : it->second;
      if (file == kFlat) {
        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddRectFilled(at, ImVec2(at.x + t, at.y + t), IM_COL32(128, 128, 255, 255));
        ImGui::Dummy(ImVec2(t, t));
      } else {
        DrawThumb(file, t, t);
      }
      ImGui::SameLine();
      ImGui::BeginGroup();
      ImGui::TextUnformatted(PartName(n).c_str());
      ImGui::SameLine();
      ImGui::TextDisabled("%s, %s x %s", n.c_str(), b["width"].Str().c_str(), b["height"].Str().c_str());
      if (ImGui::Button("Choose...", ImVec2(110 * g_scale, 0))) {
        PickInto(file, L"A belt picture");
        if (!file.empty()) g_p.belt[n] = file;
      }
      if (it != g_p.belt.end()) {
        ImGui::SameLine();
        if (ImGui::SmallButton("Clear")) g_p.belt.erase(n), Touch();
      }
      // (a new picture over the game's relief: the old plate's shapes show through it)
      if (!IsRelief(n) && g_p.belt.count(n)) {
        std::string relief;
        for (const char* end : {"B", "b"})
          if (names.count(n + end)) relief = n + end;
        if (!relief.empty() && !g_p.belt.count(relief)) {
          ImGui::TextWrapped("The game's relief for this part still has the old plate's shapes, and they show through your picture.");
          if (ImGui::SmallButton("Flat relief")) g_p.belt[relief] = kFlat, Touch();
          ImGui::SameLine();
          Hint("A plain relief instead of the game's for this part (under Relief, advanced): your picture shows as it is.");
        }
      }
      ImGui::EndGroup();
      ImGui::PopID();
    };
    // (only the entrance belt's own: the one picked up in a match - k... - stays the game's, as said below)
    for (const auto& b : (*row)["belt"].items)
      if (b["entrance"].b && !IsRelief(b["name"].Str()) && !IsShine(b["name"].Str())) part_row(b);
    if (ImGui::CollapsingHeader("Relief (advanced)")) {
      ImGui::TextWrapped("The blue pictures give each part its raised shapes in the light. Leave them, or make them flat for a "
                         "picture of your own.");
      for (const auto& b : (*row)["belt"].items)
        if (b["entrance"].b && (IsRelief(b["name"].Str()) || IsShine(b["name"].Str()))) part_row(b);
    }
  }
  DrawShape();
  if (!row || (*row)["sobj"].items.empty())
    ImGui::TextDisabled("The belt picked up in a match is still the game's %s belt.", row ? (*row)["name"].Str().c_str() : "");
}

void Draw() {
  AskTitles();
  AskStock();
  TestRun();
  Heading("Championship titles", g_p.is_new ? "A new title beside the game's: its name, its place in Universe, a first champion, its picture "
                                              "and its belt. Without the mod it's gone again; the game's titles and your save stay as they are."
                                 : "One of the game's titles with a new name, new pictures and a new look for its belt. Holders and "
                                   "title matches stay as they are. Your save isn't changed: without the mod the game's title comes back.");
  std::vector<Problem> problems;
  Problems(problems);
  ImGui::BeginChild("title_body", ImVec2(0, -48 * g_scale), false);
  if (ImGui::RadioButton("Change one of the game's titles", !g_p.is_new)) g_p.is_new = false, Touch();
  ImGui::SameLine();
  if (ImGui::RadioButton("A new title", g_p.is_new)) g_p.is_new = true, Touch();
  ImGui::Spacing();
  if (g_p.is_new && !g_titles.items.empty()) {
    DrawNew();
    ImGui::Spacing();
    DrawProblems(problems);
    ImGui::EndChild();
    switch (ModButtons(problems, false)) {
      case 1: SavePack(); break;
      case 2: InstallPack(); break;
    }
    return;
  }
  if (g_titles.items.empty()) {
    if (!g_titles_error.empty()) ImGui::TextWrapped("%s", g_titles_error.c_str());
    else if (PythonExe().empty() || ToolsDir().empty()) {
      ImGui::TextWrapped("This page needs the Mod Maker tools (Python).");
      if (ImGui::Button("Open Mod Maker tools")) OpenToolsPanel();
    } else ImGui::TextDisabled("Reading the titles...");
    ImGui::EndChild();
    return;
  }
  const Json* row = TitleRow(g_p.key);
  ImGui::SetNextItemWidth(320 * g_scale);
  if (ImGui::BeginCombo("Title to replace", row ? (*row)["name"].Str().c_str() : "Pick one")) {
    for (const auto& t : g_titles.items) {
      const std::string k = t["key"].Str();
      if (ImGui::Selectable(t["name"].Str().c_str(), k == g_p.key) && k != g_p.key) {
        g_p.key = k;
        g_p.belt.clear();  // (each belt has its own textures)
        Touch();
      }
    }
    ImGui::EndCombo();
  }
  row = TitleRow(g_p.key);
  if (!row) {
    ImGui::Spacing();
    DrawProblems(problems);
    ImGui::EndChild();
    ModButtons(problems, false);
    return;
  }
  ImGui::Spacing();
  TextField("New name", g_p.name, sizeof g_p.name, (*row)["name"].Str().c_str());
  Hint("The title's name wherever the game writes it. Empty: the game's name stays.");
  const std::string def = DefaultChampion();
  TextField("The holder is called", g_p.champion, sizeof g_p.champion, def.empty() ? "(the game's)" : def.c_str());
  Hint("\"... CHAMPION\" on the Universe rankings. Empty: the new name without its \"ship\".");
  TextField("Author (optional)", g_p.author, sizeof g_p.author);
  TextField("Version (optional)", g_p.version, sizeof g_p.version, "1.0");
  ImGui::SeparatorText("Pictures");
  if (!(*row)["art"].items.empty()) {
    ImGui::TextUnformatted("Championship art (beside the holder: Championship Scramble, Universe rankings)");
    PictureRow("art", g_p.art, L"The championship art", 200 * g_scale, 112 * g_scale);
  } else {
    ImGui::TextDisabled("The game has no championship art for this title.");
  }
  ImGui::Spacing();
  if (!(*row)["pictures"].items.empty()) {
    const Json& s = (*row)["pictures"].items[0];
    ImGui::Text("Belt picture (%s x %s)", s["width"].Str().c_str(), s["height"].Str().c_str());
    const float w = 320 * g_scale;
    PictureRow("picture", g_p.picture, L"The belt picture", w, w * float(s["height"].n) / std::max(1.0f, float(s["width"].n)));
  }
  ImGui::SeparatorText("The belt's look");
  {  // the belt model: this game's, or another game's (its own model and textures)
    std::string shown = "This game's belt";
    for (const auto& g : kBeltGames)
      if (g_p.belt_from == g[0]) shown = std::string(g[1]) + "'s belt";
    ImGui::SetNextItemWidth(260 * g_scale);
    if (ImGui::BeginCombo("Belt model", shown.c_str())) {
      if (ImGui::Selectable("This game's belt", g_p.belt_from.empty())) g_p.belt_from.clear(), Touch();
      for (const auto& g : kBeltGames) {
        const bool have = !disc_list::PathFor(g[0]).empty();
        ImGui::BeginDisabled(!have);
        if (ImGui::Selectable((std::string(g[1]) + "'s belt" + (have ? "" : " (add the disc on My game discs)")).c_str(),
                              g_p.belt_from == g[0]))
          g_p.belt_from = g[0], Touch();
        ImGui::EndDisabled();
      }
      ImGui::EndCombo();
    }
    Hint("Another WWE game's belt for this title - its model and textures, on the shoulder, round the waist, held up and in "
         "cut scenes - taken from your disc of that game when the mod is made.");
  }
  const auto& belt = (*row)["belt"].items;
  if (!g_p.belt_from.empty()) {
    ImGui::TextDisabled("The belt comes with its own textures from that game.");
  } else if (belt.empty()) {
    ImGui::TextDisabled("This title's belt has no textures to replace: its name and pictures can change.");
  } else {
    ImGui::TextWrapped("The belt in entrances, celebrations, cut scenes and when picked up in a match. Left: the game's texture. "
                       "Right: yours (any size; the same shape looks best).");
    const float t = 96 * g_scale;
    for (const auto& b : belt) {
      const std::string n = b["name"].Str();
      ImGui::PushID(n.c_str());
      DrawThumb((StockDir() / fs::u8path(g_p.key) / fs::u8path(n + ".png")).wstring(), t, t);
      ImGui::SameLine();
      auto it = g_p.belt.find(n);
      std::wstring file = it == g_p.belt.end() ? std::wstring() : it->second;
      DrawThumb(file, t, t);
      ImGui::SameLine();
      ImGui::BeginGroup();
      ImGui::Text("%s:  %s  (%s x %s)", PartName(n).c_str(), n.c_str(), b["width"].Str().c_str(), b["height"].Str().c_str());
      if (b["shared"].b) ImGui::TextDisabled("Other titles' belts use this one too.");
      if (ImGui::Button("Choose...", ImVec2(110 * g_scale, 0))) {
        PickInto(file, L"A belt texture");
        if (!file.empty()) g_p.belt[n] = file;
      }
      if (it != g_p.belt.end()) {
        ImGui::SameLine();
        if (ImGui::SmallButton("Clear")) {
          g_p.belt.erase(n);
          Touch();
        }
      }
      ImGui::EndGroup();
      ImGui::PopID();
    }
  }
  DrawShape();
  ImGui::Spacing();
  DrawProblems(problems);
  ImGui::EndChild();
  switch (ModButtons(problems, false)) {
    case 1: SavePack(); break;
    case 2: InstallPack(); break;
  }
}

std::string StateText() {
  std::string s = "title=" + g_p.key + "\nname=" + g_p.name + "\nchampion=" + g_p.champion + "\nauthor=" + g_p.author + "\nversion=" + g_p.version +
                  "\nart=" + Utf8(g_p.art) + "\npicture=" + Utf8(g_p.picture) + "\nbelt_from=" + g_p.belt_from + "\n";
  for (const auto& [k, v] : g_p.belt) s += "belt." + k + "=" + Utf8(v) + "\n";
  if (!g_p.model.empty()) {
    size_t sum = 0;
    for (const auto& [id, b] : g_p.model) sum = sum * 31 + id + b.size();
    s += "belt_model=" + g_p.model_for + " " + std::to_string(g_p.model.size()) + " " + std::to_string(sum) + "\n";
  }
  if (g_p.is_new)
    s += "new=1\nshort=" + std::string(g_p.short_name) + "\ntag=" + (g_p.tag ? "1" : "0") + "\nbrand=" + std::to_string(g_p.brand) +
         "\ncounts=" + std::to_string(g_p.counts) + "\nbase=" + g_p.base + "\ntitle_picture=" + Utf8(g_p.title_picture) +
         "\nfirst=" + g_p.first + "\n";
  return s;
}

void Reset() { g_p = TitlePack(), belt_model::Forget(); }

void WriteProject(ProjectOut& out) {
  out.Key("title", g_p.key);
  out.Key("name", g_p.name);
  out.Key("champion", g_p.champion);
  out.Key("author", g_p.author);
  out.Key("version", g_p.version);
  if (!g_p.belt_from.empty()) out.Key("belt_from", g_p.belt_from);
  if (g_p.is_new) {
    out.Key("new", "1");
    out.Key("short", g_p.short_name);
    out.Key("tag", g_p.tag ? "1" : "0");
    out.Key("brand_pick", std::to_string(g_p.brand));
    out.Key("counts", std::to_string(g_p.counts));
    out.Key("base", g_p.base);
    out.Key("first", g_p.first);
    out.File("title_picture", g_p.title_picture, "title/title_picture");
  }
  if (!g_p.model.empty() && !out.keys_only) {  // (a mod holds it as its belt/ files)
    out.Key("belt_model_for", g_p.model_for);
    for (const auto& [id, b] : g_p.model) out.files.push_back({"title/belt_model/" + std::to_string(id) + ".bin", b});
  }
  out.File("art", g_p.art, "title/art");
  out.File("picture", g_p.picture, "title/picture");
  int i = 0;
  for (const auto& [k, v] : g_p.belt) {
    out.Key("belt_name" + std::to_string(i), k);
    if (v == kFlat) out.Key("belt_flat" + std::to_string(i), "1");  // (a flat relief: no file)
    else out.File("belt" + std::to_string(i), v, "title/belt" + std::to_string(i));
    ++i;
  }
}

void ReadKeys(const ProjectIn& in) {
  g_p.key = in.Get("title");
  std::snprintf(g_p.name, sizeof g_p.name, "%s", in.Get("name").c_str());
  std::snprintf(g_p.champion, sizeof g_p.champion, "%s", in.Get("champion").c_str());
  std::snprintf(g_p.author, sizeof g_p.author, "%s", in.Get("author").c_str());
  std::snprintf(g_p.version, sizeof g_p.version, "%s", in.Get("version").c_str());
  if (!g_p.version[0]) std::snprintf(g_p.version, sizeof g_p.version, "1.0");
  g_p.belt_from = in.Get("belt_from");
  g_p.is_new = in.Get("new") == "1";
  if (g_p.is_new) {
    std::snprintf(g_p.short_name, sizeof g_p.short_name, "%s", in.Get("short").c_str());
    g_p.tag = in.Get("tag") == "1" || in.Get("kind") == "tag";
    // (a project: its picks; a mod: its manifest's brand= / like= / belt= / champion_id=)
    const std::string brand = in.Get("brand");
    g_p.brand = !in.Get("brand_pick").empty() ? in.GetInt("brand_pick", 0)
                : brand == "smackdown" ? 1 : brand == "both" ? 2 : brand == "raw" ? 0 : 3;
    const std::string like = in.Get("like");
    g_p.counts = !in.Get("counts").empty() ? in.GetInt("counts", 1)
                 : like == "WWE" || like == "WHC" ? 0 : like == "WOMENS" || like == "DIVAS" ? 2 : like == "UNIFIED_TAG" ? 3 : 1;
    g_p.base = !in.Get("base").empty() ? in.Get("base") : !in.Get("belt").empty() ? in.Get("belt") : "US";
    g_p.first = !in.Get("first").empty() ? in.Get("first") : in.Get("champion_id");
    g_p.brand = std::clamp(g_p.brand, 0, 3), g_p.counts = std::clamp(g_p.counts, 0, 3);  // (a project's numbers unchecked)
    g_p.kept_band = in.Get("belt_band"), g_p.kept_ids = in.Get("belt_ids");
  }
  g_p.kept_which = Which();
}

bool ReadProject(const ProjectIn& in) {
  ReadKeys(in);
  const std::string shapes = "title/belt_model/";
  for (const auto& e : in.files)
    if (e.name.rfind(shapes, 0) == 0) g_p.model[uint32_t(std::atoi(e.name.c_str() + shapes.size()))] = e.data;
  if (!g_p.model.empty()) g_p.model_for = in.Get("belt_model_for");
  if (!in.Get("art").empty()) g_p.art = in.Extract(in.Get("art"));
  if (!in.Get("picture").empty()) g_p.picture = in.Extract(in.Get("picture"));
  if (!in.Get("title_picture").empty()) g_p.title_picture = in.Extract(in.Get("title_picture"));
  for (int i = 0; i < 999; ++i) {
    const std::string n = std::to_string(i), k = in.Get(("belt_name" + n).c_str()), f = in.Get(("belt" + n).c_str());
    if (k.empty()) break;
    if (in.Get(("belt_flat" + n).c_str()) == "1") g_p.belt[k] = kFlat;
    else if (!f.empty()) g_p.belt[k] = in.Extract(f);
  }
  return true;
}

// A mod back into the page: textures\<owner>_<name>_<hash16>.<ext>.
bool ReadMod(const ProjectIn& in) {
  ReadKeys(in);
  for (const auto& e : in.files) {
    if (e.name == "manifest.txt" || e.name == ".mm_project.txt") continue;
    if (g_p.is_new && e.name == "picture.dds") {  // (a new title's own picture)
      g_p.title_picture = in.Extract(e.name);
      continue;
    }
    if (e.name.rfind("textures/", 0) != 0) {
      g_p.extra.push_back(e);
      continue;
    }
    const std::string stem = Utf8(fs::u8path(e.name).stem().wstring());
    const size_t a = stem.find('_'), b = stem.rfind('_');
    if (a == std::string::npos || b <= a) continue;
    const std::string owner = stem.substr(0, a), name = stem.substr(a + 1, b - a - 1);
    if (owner == "menuSD") continue;  // (the menuHD copy gives the picture)
    if (name.rfind("BG_", 0) == 0) g_p.art = in.Extract(e.name);
    else if (name.rfind("belt_", 0) == 0) g_p.picture = in.Extract(e.name);
    else g_p.belt[name] = in.Extract(e.name);
  }
  return true;
}

}  // namespace

void TestStart(const std::wstring& spec, const std::wstring& save) {
  g_test_spec = spec;
  g_test_save = save;
}

PageHooks hooks = {"title", Draw, Problems, Reset, StateText, WriteProject, ReadProject, ReadMod};

}  // namespace title_page
}  // namespace mm
