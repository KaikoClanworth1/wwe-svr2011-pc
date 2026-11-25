// Universe show page (the game: extra_universe.cpp, docs/EXTRA_UNIVERSE.md sections 15-17): a show of the player's
// own in WWE Universe. It borrows a stock show (base=raw / smackdown / superstars: its match count, roster brand and
// titles) and has its own name, arena (a stock one or an arena mod) and pictures - logo.png (256 x 128, the hub
// panel's logo), banner.png (512 x 128, the panel's background) and calendar.png (128 x 128, its tile on the
// SCHEDULE page) - and load.dds (1024 x 512 DXT5, the NOW LOADING picture on its day: arena_mods.cpp SetShowLoading;
// the game can't take a PNG there). The mod (manifest.txt type=show + the pictures) installs into <game>\Mods\Shows\<id>.
#include <algorithm>
#include <cstdio>
#include <cstring>

#include "app.h"
#include "mod_check.h"
#include "svrfmt/png.h"
#include "svrfmt/texture.h"

namespace mm {
namespace show_page {

using namespace svrfmt;

namespace {

// The stock shows a show can borrow (manifest base=).
const char* const kBases[][2] = {{"raw", "RAW"}, {"smackdown", "SmackDown"}, {"superstars", "Superstars"}};
const char* const kDays[][2] = {{"", "(no suggestion)"}, {"monday", "Monday"},   {"tuesday", "Tuesday"},
                                {"wednesday", "Wednesday"}, {"thursday", "Thursday"}, {"friday", "Friday"},
                                {"saturday", "Saturday"},   {"sunday", "Sunday"}};

// The pictures: file in the mod, size, what it is; dds: written as DXT5 (no mipmaps) and fitted whole on black bars
// (letterboxed), else a PNG covered (the overflow cut); shown: the preview's scale.
struct Slot {
  const char* file;
  int w, h;
  const char* label;
  const char* about;
  bool dds = false;
  float shown = 1.0f;
};
const Slot kSlots[] = {
    {"logo.png", 256, 128, "Logo", "The show's logo on the Universe hub's panel (256 x 128)."},
    {"banner.png", 512, 128, "Banner", "The hub panel's background behind the logo (512 x 128)."},
    {"calendar.png", 128, 128, "Calendar tile",
     "Its square on the SCHEDULE page's calendar (128 x 128). Without one the game stretches the logo."},
    {"load.dds", 1024, 512, "Loading picture",
     "The NOW LOADING screen before its matches (1024 x 512). Without one the arena's (or the game's) own is shown.",
     true, 0.5f},
};
constexpr int kSlotCount = int(sizeof kSlots / sizeof kSlots[0]);

struct Show {
  char name[48] = "", author[64] = "", version[16] = "1.0";
  int base = 0;            // kBases
  int arena = -1;          // g_arenas index; -1: the base show's own arena
  char arena_mod[96] = "";  // an arena mod's folder (Mods\Arenas): its matches play there
  int day = 0;             // kDays (a suggestion for the plan; the game doesn't read it)
  Image picture[kSlotCount];
  Picture preview[kSlotCount];
};
Show g_show;
std::wstring g_test_spec, g_test_save;  // --show-test <file> (lines name= base= arena= arena_mod= day= logo= ...)

std::string Trimmed(std::string s) {
  while (!s.empty() && (s.back() == ' ' || s.back() == '\r' || s.back() == '\t')) s.pop_back();
  size_t i = 0;
  while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
  return s.substr(i);
}

// Any picture -> w x h, whole: scaled to fit (never stretched), centred on black bars.
Image Letterbox(const Image& src, int w, int h) {
  if (src.w <= 0 || src.h <= 0) return {};
  const double s = std::min(double(w) / src.w, double(h) / src.h);
  const int sw = std::clamp(int(src.w * s + 0.5), 1, w), sh = std::clamp(int(src.h * s + 0.5), 1, h);
  const Image fitted = Resize(src, sw, sh);
  Image out;
  out.w = w, out.h = h;
  out.rgba.assign(size_t(w) * h * 4, 0);
  for (size_t i = 3; i < out.rgba.size(); i += 4) out.rgba[i] = 255;
  const int x0 = (w - sw) / 2, y0 = (h - sh) / 2;
  for (int y = 0; y < sh; ++y)
    for (int x = 0; x < sw; ++x) {  // (over black: a transparent part shows the bars' black)
      const uint8_t* a = &fitted.rgba[(size_t(y) * sw + x) * 4];
      uint8_t* o = &out.rgba[(size_t(y + y0) * w + x + x0) * 4];
      for (int c = 0; c < 3; ++c) o[c] = uint8_t(a[c] * a[3] / 255);
    }
  return out;
}

// Any picture -> w x h, covered (no squashing: the middle kept, the overflow cut).
Image Fit(const Image& src, int w, int h) {
  if (src.w <= 0 || src.h <= 0) return {};
  const double s = std::max(double(w) / src.w, double(h) / src.h);
  const int sw = std::max(w, int(src.w * s + 0.5)), sh = std::max(h, int(src.h * s + 0.5));
  const Image big = Resize(src, sw, sh);
  Image out;
  out.w = w, out.h = h;
  out.rgba.assign(size_t(w) * h * 4, 0);
  const int x0 = (sw - w) / 2, y0 = (sh - h) / 2;
  for (int y = 0; y < h; ++y)
    std::memcpy(&out.rgba[size_t(y) * w * 4], &big.rgba[(size_t(y + y0) * sw + x0) * 4], size_t(w) * 4);
  return out;
}

void SetPicture(int k, Image img) {
  g_show.picture[k] = img.w == kSlots[k].w && img.h == kSlots[k].h ? std::move(img)
                     : kSlots[k].dds                                ? Letterbox(img, kSlots[k].w, kSlots[k].h)
                                                                    : Fit(img, kSlots[k].w, kSlots[k].h);
  g_show.preview[k].Set(g_show.picture[k]);
  Touch();
}

bool LoadInto(int k, const std::wstring& file) {
  Image img;
  if (!LoadPicture(file, img)) return false;
  SetPicture(k, std::move(img));
  return true;
}

// PNG bytes (the encoder writes a file: through a temp one).
Bytes PngBytes(const Image& img) {
  std::error_code ec;
  const fs::path tmp = fs::temp_directory_path(ec) / L"svr2011_mm_show.png";
  Bytes out;
  if (SavePng(PathStr(tmp), img)) ReadFile(PathStr(tmp), out);
  fs::remove(tmp, ec);
  return out;
}

std::string ShowId() { return IdFrom(g_show.name, "show"); }

// The installed arena mods' folders (Mods\Arenas), for the picker.
std::vector<std::string> ArenaMods() {
  std::vector<std::string> out;
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(fs::path(g_game) / L"Mods" / L"Arenas", ec))
    if (e.is_directory(ec) && e.path().filename().wstring()[0] != L'.' && fs::exists(e.path() / L"manifest.txt", ec))
      out.push_back(Utf8(e.path().filename().wstring()));
  std::sort(out.begin(), out.end());
  return out;
}

std::string ManifestText() {
  std::string man = std::string("type=show\nid=") + ShowId() + "\nname=" + g_show.name + "\nbase=" + kBases[g_show.base][0];
  if (g_show.arena >= 0) man += "\narena=" + std::to_string(g_arenas[g_show.arena].number);
  if (g_show.arena_mod[0]) man += std::string("\narena_mod=") + g_show.arena_mod;
  if (g_show.day > 0) man += std::string("\nday=") + kDays[g_show.day][0];
  man += std::string("\nauthor=") + g_show.author + "\nversion=" + g_show.version + "\n" + MadeWith();
  return man;
}

void Problems(std::vector<Problem>& p) {
  if (!g_show.name[0]) p.push_back(Error("The show has no name yet."));
  if (std::strchr(g_show.name, ',')) p.push_back(Error("The name has a comma: the Universe plan can't name it."));
  if (g_show.picture[0].rgba.empty())
    p.push_back(Warning("No logo: the hub shows the base show's own logo on this show's day."));
  if (g_show.arena_mod[0]) {
    std::error_code ec;
    if (!fs::exists(fs::path(g_game) / L"Mods" / L"Arenas" / fs::u8path(g_show.arena_mod), ec))
      p.push_back(Warning(std::string("The arena mod \"") + g_show.arena_mod +
                          "\" isn't installed here: players without it get the base show's arena."));
  }
}

bool BuildMod(std::vector<ZipEntry>& files) {
  std::vector<Problem> p;
  Problems(p);
  for (const auto& x : p)
    if (x.error) {
      Status(x.text);
      return false;
    }
  const std::string man = ManifestText();
  files.push_back({"manifest.txt", Bytes(man.begin(), man.end())});
  AddModProject(files, ModProjectText(PageId::kShow));
  for (int k = 0; k < kSlotCount; ++k)
    if (!g_show.picture[k].rgba.empty()) {
      Bytes png = kSlots[k].dds ? DdsEncode(g_show.picture[k], DxtFormat::kDxt5, false) : PngBytes(g_show.picture[k]);
      if (png.empty()) {
        Status(std::string("The ") + kSlots[k].file + " picture could not be written.");
        return false;
      }
      files.push_back({kSlots[k].file, std::move(png)});
    }
  return true;
}

void SaveMod() {
  std::vector<ZipEntry> files;
  if (!BuildMod(files)) return;
  const std::wstring f = PickFile(true, L"Save the show", kModFilter, 1, L"svrmod", (Wide(ShowId()) + L".svrmod").c_str());
  if (f.empty()) return;
  if (WriteFile(Utf8(f), ZipWrite(files))) Status("Saved " + Utf8(f) + " (add it in the launcher's Mods tab with +).");
  else Status("The show could not be written.");
}

void InstallMod() {
  std::vector<ZipEntry> files;
  if (!BuildMod(files)) return;
  const fs::path dir = fs::path(g_game) / L"Mods" / L"Shows" / fs::u8path(ShowId());
  std::string why;
  if (!InstallModFiles(dir, files, &why)) {
    Status("Not installed: " + why);
    return;
  }
  Status("Installed: WWE Universe can put the show on a day of the week from the next game start (" + PathStr(dir) + ")." +
         InstallReport("Shows", dir));
}

// --show-test: a spec file (name= base= arena=<number> arena_mod= day= author= logo=<picture> banner= calendar=
// loading=),
// then --test-show-save <file.svrmod> or "install"; the Mod Maker closes after.
void RunTest() {
  Bytes spec;
  if (!ReadFile(Utf8(g_test_spec), spec)) {
    Log("test: no show spec " + Utf8(g_test_spec));
    return;
  }
  const std::string text(spec.begin(), spec.end());
  g_show = Show();
  std::snprintf(g_show.name, sizeof g_show.name, "%s", Trimmed(Value(text, "name")).c_str());
  std::snprintf(g_show.author, sizeof g_show.author, "%s", Trimmed(Value(text, "author")).c_str());
  std::snprintf(g_show.arena_mod, sizeof g_show.arena_mod, "%s", Trimmed(Value(text, "arena_mod")).c_str());
  const std::string base = Lower(Trimmed(Value(text, "base")));
  for (int i = 0; i < 3; ++i)
    if (base == kBases[i][0]) g_show.base = i;
  if (const std::string a = Trimmed(Value(text, "arena")); !a.empty())
    for (int i = 0; i < 20; ++i)
      if (g_arenas[i].number == std::atoi(a.c_str())) g_show.arena = i;
  const std::string day = Lower(Trimmed(Value(text, "day")));
  for (int i = 1; i < 8; ++i)
    if (day == kDays[i][0]) g_show.day = i;
  const char* const keys[] = {"logo", "banner", "calendar", "loading"};
  for (int k = 0; k < kSlotCount; ++k)
    if (const std::string f = Trimmed(Value(text, keys[k])); !f.empty() && !LoadInto(k, Wide(f))) Log("test: no picture " + f);
  if (!g_test_save.empty()) {
    if (g_test_save == L"install") InstallMod();
    else {
      std::vector<ZipEntry> files;
      if (BuildMod(files) && WriteFile(Utf8(g_test_save), ZipWrite(files))) Log("test: saved " + Utf8(g_test_save));
      else Log("test: show NOT saved");
    }
    PostMessageW(g_wnd, WM_CLOSE, 0, 0);
  }
}

void Draw() {
  if (!g_test_spec.empty()) {
    RunTest();
    g_test_spec.clear();
  }
  Heading("Universe show", "A show of your own in WWE Universe: it borrows a stock show's matches, roster and titles, with "
                           "its own name, arena and pictures. Players put it on a day of the week in the Universe plan.");
  std::vector<Problem> problems;
  Problems(problems);
  ImGui::BeginChild("show_body", ImVec2(0, -48 * g_scale), false);
  TextField("Show name", g_show.name, sizeof g_show.name, "NXT");
  Hint("As the game shows it: up to 47 characters, no comma.");
  ImGui::SetNextItemWidth(320 * g_scale);
  if (ImGui::BeginCombo("Based on", kBases[g_show.base][1])) {
    for (int i = 0; i < 3; ++i)
      if (ImGui::Selectable(kBases[i][1], g_show.base == i)) g_show.base = i, Touch();
    ImGui::EndCombo();
  }
  Hint("The stock show it borrows: its number of matches, its roster's brand and its titles.");
  ImGui::SetNextItemWidth(320 * g_scale);
  if (ImGui::BeginCombo("Arena", g_show.arena < 0 ? "The base show's arena" : g_arenas[g_show.arena].name)) {
    if (ImGui::Selectable("The base show's arena", g_show.arena < 0)) g_show.arena = -1, Touch();
    for (int i = 0; i < 20; ++i)
      if (ImGui::Selectable(g_arenas[i].name, g_show.arena == i)) g_show.arena = i, Touch();
    ImGui::EndCombo();
  }
  ImGui::SetNextItemWidth(320 * g_scale);
  if (ImGui::BeginCombo("Arena mod", g_show.arena_mod[0] ? g_show.arena_mod : "(none)")) {
    if (ImGui::Selectable("(none)", !g_show.arena_mod[0])) g_show.arena_mod[0] = 0, Touch();
    for (const auto& m : ArenaMods())
      if (ImGui::Selectable(m.c_str(), m == g_show.arena_mod))
        std::snprintf(g_show.arena_mod, sizeof g_show.arena_mod, "%s", m.c_str()), Touch();
    ImGui::EndCombo();
  }
  Hint("An installed arena mod its matches play in (put on the arena above, else the base show's). Players without it "
       "get the base show's arena.");
  ImGui::SetNextItemWidth(320 * g_scale);
  if (ImGui::BeginCombo("Day (suggestion)", kDays[g_show.day][1])) {
    for (int i = 0; i < 8; ++i)
      if (ImGui::Selectable(kDays[i][1], g_show.day == i)) g_show.day = i, Touch();
    ImGui::EndCombo();
  }
  TextField("Author (optional)", g_show.author, sizeof g_show.author);
  TextField("Version (optional)", g_show.version, sizeof g_show.version, "1.0");
  ImGui::Separator();
  for (int k = 0; k < kSlotCount; ++k) {
    ImGui::PushID(k);
    ImGui::TextUnformatted(kSlots[k].label);
    ImGui::SameLine();
    Hint(kSlots[k].about);
    const float s = kSlots[k].shown * g_scale;
    if (!g_show.picture[k].rgba.empty())
      ImGui::Image(g_show.preview[k].Id(), ImVec2(kSlots[k].w * s, kSlots[k].h * s));
    else
      ImGui::Dummy(ImVec2(kSlots[k].w * s, kSlots[k].h * s));
    ImGui::SameLine();
    ImGui::BeginGroup();
    if (ImGui::Button("Pick a picture...", ImVec2(180 * g_scale, 0))) {
      const auto f = PickFile(false, L"The show's picture", kPictureFilter, 1, nullptr, nullptr);
      if (!f.empty() && !LoadInto(k, f)) Status("That picture could not be read.");
    }
    if (!g_show.picture[k].rgba.empty() && ImGui::Button("Remove", ImVec2(180 * g_scale, 0))) {
      g_show.picture[k] = Image();
      Touch();
    }
    ImGui::TextDisabled(kSlots[k].dds ? "any size: fitted whole to %d x %d (black bars)" : "any size: fitted to %d x %d",
                        kSlots[k].w, kSlots[k].h);
    ImGui::EndGroup();
    ImGui::PopID();
  }
  ImGui::Spacing();
  DrawProblems(problems);
  ImGui::EndChild();
  switch (ModButtons(problems, false)) {
    case 1: SaveMod(); break;
    case 2: InstallMod(); break;
  }
}

std::string StateText() {
  std::string s = ManifestText();
  for (int k = 0; k < kSlotCount; ++k) s += std::to_string(g_show.picture[k].rgba.size()) + "\n";
  return s;
}

void Reset() { g_show = Show(); }

void WriteProject(ProjectOut& out) {
  out.Key("name", g_show.name);
  out.Key("base", kBases[g_show.base][0]);
  out.Key("arena", g_show.arena >= 0 ? std::to_string(g_arenas[g_show.arena].number) : "");
  out.Key("arena_mod", g_show.arena_mod);
  out.Key("day", kDays[g_show.day][0]);
  out.Key("author", g_show.author);
  out.Key("version", g_show.version);
  for (int k = 0; k < kSlotCount; ++k)
    out.Png(std::string("picture_") + kSlots[k].file, g_show.picture[k], std::string("show/") + std::to_string(k));
}

bool Read(const ProjectIn& in, bool mod) {
  g_show = Show();
  std::snprintf(g_show.name, sizeof g_show.name, "%s", in.Get("name").c_str());
  std::snprintf(g_show.author, sizeof g_show.author, "%s", in.Get("author").c_str());
  std::snprintf(g_show.version, sizeof g_show.version, "%s", in.Get("version").c_str());
  if (!g_show.version[0]) std::snprintf(g_show.version, sizeof g_show.version, "1.0");
  std::snprintf(g_show.arena_mod, sizeof g_show.arena_mod, "%s", in.Get("arena_mod").c_str());
  const std::string base = Lower(in.Get("base"));
  for (int i = 0; i < 3; ++i)
    if (base == kBases[i][0]) g_show.base = i;
  if (const std::string a = in.Get("arena"); !a.empty())
    for (int i = 0; i < 20; ++i)
      if (g_arenas[i].number == std::atoi(a.c_str())) g_show.arena = i;
  const std::string day = Lower(in.Get("day"));
  for (int i = 1; i < 8; ++i)
    if (day == kDays[i][0]) g_show.day = i;
  for (int k = 0; k < kSlotCount; ++k) {
    Image img;
    if (mod) {
      const ZipEntry* e = in.Find(kSlots[k].file);
      if (e && (kSlots[k].dds ? DdsDecode(e->data, img) : LoadImageMemory(e->data.data(), e->data.size(), img)))
        SetPicture(k, std::move(img));
    } else if (in.Png((std::string("picture_") + kSlots[k].file).c_str(), img)) {
      SetPicture(k, std::move(img));
    }
  }
  return true;
}

}  // namespace

void TestStart(const std::wstring& spec, const std::wstring& save) {
  g_test_spec = spec;
  g_test_save = save;
}

PageHooks hooks = {
    "show", Draw, Problems, Reset, StateText, WriteProject,
    [](const ProjectIn& in) { return Read(in, false); },
    [](const ProjectIn& in) { return Read(in, true); },
};

}  // namespace show_page
}  // namespace mm
