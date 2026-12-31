#include "belt_model.h"

#include <algorithm>
#include <cstdlib>
#include <memory>

#include "svrfmt/belt_copy.h"
#include "svrfmt/pac.h"

namespace mm {
namespace belt_model {

using namespace svrfmt;

namespace {

bool g_carry = true;
std::wstring g_dir;              // the last export's or import's folder
std::vector<std::string> g_said, g_warned;
std::string g_failed, g_for;     // (g_for: the title the report is about)
std::string g_now;               // the title drawn now
int g_opened = 0;                // (counts projects: Forget)

// A band's copies back under the game's ids and texture names (BeltIdInBand and BeltRenames, the other way).
// `plain`: the game's names without an id before them (nameplate_b).
bool FromBand(const Source& src, uint32_t id, const Bytes& blob, const std::set<std::string>& plain, uint32_t& to, Bytes& out) {
  std::map<uint32_t, uint32_t> back;
  for (uint32_t i : src.ids) back.emplace(BeltIdInBand(i, src.band), i);
  const auto it = back.find(id);
  if (it == back.end()) return false;
  to = it->second;
  std::map<std::string, std::string> rename;
  std::vector<PachEntry> parts;
  if (!PachRead(BeltUnpacked(blob), parts)) return false;
  for (const auto& p : parts) {
    std::vector<BundleTexture> tex;
    const Bytes raw = BeltUnpacked(p.data);
    if (!IsTextureBundle(raw) || !BundleRead(raw, tex)) continue;
    for (const auto& t : tex) {
      if (t.name.size() < 5 || !std::all_of(t.name.begin(), t.name.begin() + 4, [](char c) { return c >= '0' && c <= '9'; })) continue;
      const auto b = back.find(uint32_t(std::atoi(t.name.substr(0, 4).c_str())));
      if (b == back.end()) continue;
      std::string was = std::to_string(b->second) + t.name.substr(4);
      for (const auto& n : plain)
        if (n.substr(4) == t.name.substr(4)) was = n;
      rename[t.name] = was;
    }
  }
  return BeltEntryCopy(blob, rename, {}, [](const Image&, int, int, DxtFormat) { return Bytes(); }, out);
}

void Say(const BeltReport& rep, const std::string& what) {
  for (const auto& l : rep.lines) Log(what + ": " + l);
  for (const auto& w : rep.warnings) Log(what + ": " + w);
  if (!rep.error.empty()) Log(what + ": " + rep.error);
}

bool ExportNow(const Source& src, const BeltEntries& model, const std::wstring& dir, std::string& said) {
  BeltEntries all;
  BeltReport rep;
  if (!Entries(src, model, all, nullptr, rep.error) || !BeltExport(all, Utf8(dir), rep)) {
    Say(rep, "belt export");
    said = "The belt could not be exported: " + rep.error;
    return false;
  }
  Say(rep, "belt export");
  said = "The belt is in " + Utf8(dir) + ": " + std::to_string(rep.shapes) + " shapes and its pictures. Change the \"stretched\" one, then import the folder.";
  return true;
}

// -> the model with the import in it (of another game's belt every entry: this game hasn't them)
bool ImportNow(const Source& src, const BeltEntries& model, const std::wstring& path, bool carry, BeltEntries& out, BeltReport& rep) {
  BeltEntries all, made;
  const bool ok = Entries(src, model, all, nullptr, rep.error) && BeltImport(all, Utf8(path), carry, made, rep);
  Say(rep, "belt import");
  if (!ok) return false;
  out = src.carried_only ? all : model;
  for (auto& [id, b] : made) out[id] = std::move(b);
  return true;
}

void Report(const std::string& key, const BeltReport& rep) {
  g_for = key, g_said = rep.lines, g_warned = rep.warnings, g_failed = rep.error;
}

}  // namespace

bool Entries(const Source& src, const BeltEntries& model, BeltEntries& out, std::set<uint32_t>* own, std::string& err) {
  out.clear();
  if (!src.carried_only) {
    Bytes pac;
    if (!ReadFile(PathStr(fs::path(g_game) / L"pac" / L"evt" / L"evtobj.pac"), pac) || !BeltEntriesOf(pac, src.ids, out)) {
      err = "the game's pac\\evt\\evtobj.pac can't be read (the game folder on My game).";
      return false;
    }
  }
  std::set<std::string> plain;
  if (src.band)
    for (const auto& [id, blob] : out) {
      std::vector<PachEntry> parts;
      if (!PachRead(BeltUnpacked(blob), parts)) continue;
      for (const auto& p : parts) {
        std::vector<BundleTexture> tex;
        const Bytes raw = BeltUnpacked(p.data);
        if (!IsTextureBundle(raw) || !BundleRead(raw, tex)) continue;
        for (const auto& t : tex)
          if (t.name.size() >= 5 && !std::all_of(t.name.begin(), t.name.begin() + 4, [](char c) { return c >= '0' && c <= '9'; })) plain.insert(t.name);
      }
    }
  for (const auto& e : src.carried) {
    if (e.name.rfind("belt/", 0) != 0) continue;
    uint32_t id = uint32_t(std::atoi(e.name.c_str() + 5));
    Bytes b = e.data;
    if (src.band && !FromBand(src, uint32_t(std::atoi(e.name.c_str() + 5)), e.data, plain, id, b)) continue;
    if (std::find(src.ids.begin(), src.ids.end(), id) == src.ids.end()) continue;
    out[id] = std::move(b);
    if (own) own->insert(id);
  }
  for (const auto& [id, b] : model) {
    out[id] = b;
    if (own) own->insert(id);
  }
  if (out.empty()) err = "this belt has no model of its own.";
  return !out.empty();
}

bool Export(const Source& src, const BeltEntries& model, const std::wstring& dir) {
  std::string said;
  const bool ok = ExportNow(src, model, dir, said);
  Status(said);
  return ok;
}

bool Import(const std::string& which, const Source& src, BeltEntries& model, const std::wstring& path, bool carry) {
  BeltReport rep;
  BeltEntries out;
  const bool ok = ImportNow(src, model, path, carry, out, rep);
  if (ok) model = std::move(out);
  Report(which, rep);
  return ok;
}

void Forget() {
  ++g_opened;
  g_for.clear(), g_said.clear(), g_warned.clear(), g_failed.clear();
}

void Draw(const std::string& which, const std::function<Source()>& source, const BeltEntries& model,
          const std::function<void(BeltEntries)>& set) {
  g_now = which;
  ImGui::PushID("belt_model");
  ImGui::SeparatorText("The belt's shape");
  ImGui::TextWrapped("Reshape the belt in Blender: export it, change the FBX, import the folder again. Its bones and pictures come along.");
  ImGui::BeginDisabled(Busy());
  if (ImGui::Button("Export for Blender...")) {
    const std::wstring in = PickFolder(L"Where the belt's folder goes", g_dir.empty() ? std::wstring() : fs::path(g_dir).parent_path().wstring());
    if (!in.empty()) {
      const Source src = source();
      // (a folder of its own each time: an earlier export may hold work)
      std::error_code ec;
      const std::string name = src.key + " belt";
      fs::path dir = fs::path(in) / fs::u8path(name);
      for (int i = 2; fs::exists(dir, ec) && i < 1000; ++i) dir = fs::path(in) / fs::u8path(name + " " + std::to_string(i));
      g_dir = dir.wstring();
      Status("Exporting the belt ...");
      RunInBackground([src, model, dir] {
        std::string said;
        const bool ok = ExportNow(src, model, dir.wstring(), said);
        Status(said);
        if (ok) OnUiThread([dir] { ShellOpen(dir.wstring()); });
      });
    }
  }
  ImGui::SameLine();
  if (ImGui::Button("Import from Blender...")) {
    const std::wstring dir = PickFolder(L"The belt's folder (the one it was exported to)", g_dir);
    if (!dir.empty()) {
      g_dir = dir;
      Status("Importing the belt ...");
      const bool carry = g_carry;
      RunInBackground([src = source(), which, set, opened = g_opened, model, dir, carry] {
        const auto rep = std::make_shared<BeltReport>();
        const auto out = std::make_shared<BeltEntries>();
        const bool ok = ImportNow(src, model, dir, carry, *out, *rep);
        OnUiThread([which, set, opened, rep, out, ok] {
          if (g_now != which || g_opened != opened) return Status("The belt's import was left out: another title was picked meanwhile.");
          Report(which, *rep);
          if (!ok) return Status("The belt was not imported: " + rep->error);
          set(std::move(*out));
          Touch();
          Status("The belt has your shape: " + std::to_string(rep->changed) + " of its " + std::to_string(rep->shapes) + " shapes changed.");
        });
      });
    }
  }
  ImGui::EndDisabled();
  ImGui::Checkbox("Make the other shapes from the stretched one", &g_carry);
  Hint("The game has 7 to 9 models of a belt: stretched out, folded, round the waist, in entrances ... With this on you change only "
       "the stretched one. A shape whose own file you changed is taken as you made it.\n\nThe Hardcore belt: gaps can show in its folded shape made this way. "
       "Change the folded shape's own FBX for that one.");
  if (!model.empty()) {
    ImGui::Text("Your own shape: %d models.", int(model.size()));
    ImGui::SameLine();
    if (ImGui::SmallButton("Back to the game's shape")) set({}), Forget(), Touch();
  }
  if (g_for == which) {
    if (!g_failed.empty()) ImGui::TextWrapped("Not imported: %s", g_failed.c_str());
    for (const auto& w : g_warned) ImGui::TextWrapped("- %s", w.c_str());
    if (!g_said.empty() && ImGui::TreeNode("What was imported")) {
      for (const auto& l : g_said) ImGui::TextWrapped("%s", l.c_str());
      ImGui::TreePop();
    }
  }
  ImGui::PopID();
}

}  // namespace belt_model
}  // namespace mm
