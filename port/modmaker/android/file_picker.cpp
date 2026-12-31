// The Mod Maker on Android: the file dialogs (file_picker.h).
#include "file_picker.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <memory>
#include <mutex>
#include <set>
#include <thread>

#include "imgui.h"
#include "shell.h"

namespace mm::android {
namespace {

namespace fs = std::filesystem;

enum class Kind { kOpen, kOpenMany, kSave, kFolder };

struct Entry {
  std::string name;
  bool dir = false;
  uintmax_t size = 0;
};

// One folder's listing, read on a worker (shared storage is FUSE: a big folder takes a moment, and the dialog must
// keep drawing). The worker owns a shared_ptr, so a listing still running when the dialog closes harms nothing.
struct Listing {
  std::string dir;
  std::atomic<bool> done{false};
  bool failed = false;
  std::vector<Entry> entries;
};

std::string g_last_dir;  // (for the session; the page framework's settings keep it across starts later)
// Saving has a last folder of its own: after a model was picked in the game's pac/ch, "Save as mod" opened there
// and one tap would have put a mod among the game's own files (seen on a Fold, 31 Dec 2026). And whatever the
// page asks for, a save dialog never OPENS inside the game's pac folder (the player can still walk there).
std::string g_last_save_dir;
bool InGamePac(const std::string& dir) {
  const std::string game = GameFolder();
  if (game.empty()) return false;
  const std::string pac = game + "/pac";
  return dir == pac || dir.rfind(pac + "/", 0) == 0;
}

std::string Lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
  return s;
}

// "*.png;*.jpg" -> {".png", ".jpg"}; empty = every file.
std::vector<std::string> Extensions(const std::string& pattern) {
  std::vector<std::string> out;
  size_t at = 0;
  while (at <= pattern.size()) {
    size_t end = pattern.find(';', at);
    if (end == std::string::npos) end = pattern.size();
    std::string one = Lower(pattern.substr(at, end - at));
    while (!one.empty() && one.front() == ' ') one.erase(one.begin());
    if (one == "*.*" || one == "*") return {};
    if (one.rfind("*.", 0) == 0) out.push_back(one.substr(1));
    at = end + 1;
  }
  return out;
}

bool Matches(const std::string& name, const std::vector<std::string>& exts) {
  if (exts.empty()) return true;
  const std::string low = Lower(name);
  for (const std::string& e : exts)
    if (low.size() >= e.size() && low.compare(low.size() - e.size(), e.size(), e) == 0) return true;
  return false;
}

std::shared_ptr<Listing> StartListing(const std::string& dir) {
  auto l = std::make_shared<Listing>();
  l->dir = dir;
  std::thread([l] {
    std::error_code ec;
    fs::directory_iterator it(l->dir, ec), end;
    l->failed = bool(ec);
    for (; !ec && it != end; it.increment(ec)) {
      Entry e;
      e.name = it->path().filename().string();
      if (e.name.empty() || e.name[0] == '.') continue;  // (hidden: .nomedia, .thumbnails ...)
      std::error_code e2;
      e.dir = it->is_directory(e2);
      if (!e.dir) e.size = it->file_size(e2);
      l->entries.push_back(std::move(e));
    }
    std::sort(l->entries.begin(), l->entries.end(), [](const Entry& a, const Entry& b) {
      if (a.dir != b.dir) return a.dir;
      return Lower(a.name) < Lower(b.name);
    });
    l->done = true;
  }).detach();
  return l;
}

std::string SizeText(uintmax_t n) {
  char b[32];
  if (n >= 1048576) std::snprintf(b, sizeof b, "%.1f MB", double(n) / 1048576.0);
  else std::snprintf(b, sizeof b, "%.0f KB", double(n) / 1024.0 + 0.5);
  return b;
}

std::vector<std::string> Pick(Kind kind, const PickOptions& o) {
  std::vector<std::string> result;
  const std::vector<std::string> exts = Extensions(o.pattern);
  std::error_code ec;
  const std::string& last = kind == Kind::kSave ? g_last_save_dir : g_last_dir;
  std::string dir = !o.start.empty() && fs::is_directory(o.start, ec) ? o.start
                    : !last.empty() && fs::is_directory(last, ec) ? last
                    : DownloadFolder();
  if (kind == Kind::kSave && InGamePac(dir)) dir = DownloadFolder();
  std::shared_ptr<Listing> listing = StartListing(dir);
  std::set<std::string> chosen;  // kOpenMany: names in `dir`
  char name[256] = "";
  std::snprintf(name, sizeof name, "%s", o.name.c_str());
  std::string ask_replace;       // kSave: the file that exists already
  std::string problem;
  const float ui = UiScaleUsed();

  struct Place {
    const char* label;
    std::string path;
  };
  std::vector<Place> places = {{"Download", DownloadFolder()}, {"Documents", "/storage/emulated/0/Documents"}};
  if (const std::string game = GameFolder(); !game.empty()) {
    places.push_back({"Game", game});
    places.push_back({"Mods", game + "/Mods"});
  }
  places.push_back({"Phone", "/storage/emulated/0"});

  auto go = [&](const std::string& to) {
    dir = to;
    listing = StartListing(dir);
    chosen.clear();
    problem.clear();
  };
  auto finish = [&](std::vector<std::string> files) {
    result = std::move(files);
    (kind == Kind::kSave ? g_last_save_dir : g_last_dir) = dir;
  };

  bool open = true;
  RunModal([&]() -> bool {
    if (!open) return false;
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {  // (Back)
      if (!ask_replace.empty()) ask_replace.clear();
      else return false;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    ImGui::Begin("##mm_pick", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::TextUnformatted(o.title.empty() ? "Pick a file" : o.title.c_str());
    ImGui::Separator();

    // The places, then where we are with "Up".
    for (size_t i = 0; i < places.size(); ++i) {
      if (i) ImGui::SameLine();
      if (ImGui::Button(places[i].label)) go(places[i].path);
    }
    const fs::path here(dir);
    ImGui::BeginDisabled(!here.has_parent_path() || here == here.root_path() || dir == "/storage/emulated/0");
    if (ImGui::Button("Up")) go(here.parent_path().string());
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextWrapped("%s", dir.c_str());

    const float row = ImGui::GetFrameHeightWithSpacing();
    const float below = row * (kind == Kind::kSave ? 2.2f : 1.2f) + (problem.empty() ? 0 : row);
    ImGui::BeginChild("list", ImVec2(0, -below), ImGuiChildFlags_Borders);
    if (!listing->done) {
      ImGui::TextDisabled("Reading the folder...");
    } else if (listing->failed) {
      ImGui::TextDisabled("This folder can't be read.");
    } else {
      int shown = 0;
      const ImVec2 tall(0, ImGui::GetFontSize() * 1.9f);  // (rows a finger hits)
      for (const Entry& e : listing->entries) {
        if (!e.dir && (kind == Kind::kFolder || !Matches(e.name, exts))) continue;
        ++shown;
        ImGui::PushID(e.name.c_str());
        if (e.dir) {
          if (ImGui::Selectable(("[ ] " + e.name).c_str(), false, 0, tall)) {
            const std::string to = (fs::path(dir) / e.name).string();
            ImGui::PopID();
            go(to);
            break;  // (the listing changed under the loop)
          }
        } else {
          const bool on = chosen.count(e.name) != 0 || (kind == Kind::kSave && e.name == name);
          if (ImGui::Selectable(e.name.c_str(), on, 0, tall)) {
            const std::string full = (fs::path(dir) / e.name).string();
            if (kind == Kind::kOpen) {
              finish({full});
              open = false;
            } else if (kind == Kind::kOpenMany) {
              if (!chosen.erase(e.name)) chosen.insert(e.name);
            } else if (kind == Kind::kSave) {
              std::snprintf(name, sizeof name, "%s", e.name.c_str());
            }
          }
          ImGui::SameLine(ImGui::GetContentRegionAvail().x - 90 * ui);
          ImGui::TextDisabled("%s", SizeText(e.size).c_str());
        }
        ImGui::PopID();
      }
      if (!shown) ImGui::TextDisabled(kind == Kind::kFolder ? "No folders in here." : "Nothing in this folder fits.");
    }
    ImGui::EndChild();

    if (!problem.empty()) ImGui::TextColored(ImVec4(1, 0.5f, 0.4f, 1), "%s", problem.c_str());
    if (kind == Kind::kSave) {
      ImGui::SetNextItemWidth(-1);
      ImGui::InputTextWithHint("##name", "File name", name, sizeof name);
    }
    if (ImGui::Button("Cancel", ImVec2(140 * ui, 0))) open = false;
    ImGui::SameLine();
    if (kind == Kind::kOpenMany) {
      ImGui::BeginDisabled(chosen.empty());
      char label[48];
      std::snprintf(label, sizeof label, "Open %d", int(chosen.size()));
      if (ImGui::Button(label, ImVec2(160 * ui, 0))) {
        std::vector<std::string> files;
        for (const std::string& n : chosen) files.push_back((fs::path(dir) / n).string());
        finish(std::move(files));
        open = false;
      }
      ImGui::EndDisabled();
    } else if (kind == Kind::kFolder) {
      if (ImGui::Button("Use this folder", ImVec2(220 * ui, 0))) {
        finish({dir});
        open = false;
      }
    } else if (kind == Kind::kSave) {
      if (ImGui::Button("Save", ImVec2(160 * ui, 0))) {
        std::string n = name;
        while (!n.empty() && (n.back() == ' ' || n.back() == '.')) n.pop_back();
        if (n.empty()) {
          problem = "Type a name for the file.";
        } else if (n.find('/') != std::string::npos || n.find('\\') != std::string::npos) {
          problem = "A file name can't have / or \\ in it.";
        } else {
          if (!o.extension.empty() && fs::path(n).extension().empty()) n += "." + o.extension;
          const std::string full = (fs::path(dir) / n).string();
          std::error_code e2;
          if (fs::exists(full, e2)) ask_replace = full;
          else finish({full}), open = false;
        }
      }
    }

    if (!ask_replace.empty()) ImGui::OpenPopup("Replace the file?");
    if (ImGui::BeginPopupModal("Replace the file?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
      ImGui::Text("%s is there already.", fs::path(ask_replace).filename().string().c_str());
      if (ImGui::Button("Replace it", ImVec2(180 * ui, 0))) {
        finish({ask_replace});
        open = false;
        ImGui::CloseCurrentPopup();
      }
      ImGui::SameLine();
      if (ImGui::Button("No", ImVec2(120 * ui, 0))) {
        ask_replace.clear();
        ImGui::CloseCurrentPopup();
      }
      ImGui::EndPopup();
    }
    ImGui::End();
    return open;
  });
  return result;
}

}  // namespace

std::string PickOpen(const PickOptions& o) {
  const auto r = Pick(Kind::kOpen, o);
  return r.empty() ? std::string() : r[0];
}
std::vector<std::string> PickOpenMany(const PickOptions& o) { return Pick(Kind::kOpenMany, o); }
std::string PickSave(const PickOptions& o) {
  const auto r = Pick(Kind::kSave, o);
  return r.empty() ? std::string() : r[0];
}
std::string PickFolder(const PickOptions& o) {
  const auto r = Pick(Kind::kFolder, o);
  return r.empty() ? std::string() : r[0];
}

}  // namespace mm::android
