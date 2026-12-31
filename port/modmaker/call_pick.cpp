#include "call_pick.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "app.h"
#include "audio_out.h"
#include "disc_list.h"
#include "imgui.h"
#include "json.h"
#include "tool_run.h"

namespace mm {
namespace call_pick {

namespace {

namespace fs = std::filesystem;

const char* const kGames[] = {"wwe12", "wwe13", "wwe2k16", "wwe2k17"};  // (tools/ra_calls.py FILES)

bool g_open = false, g_want_open = false;
std::string g_from;
int g_id = -1;
char g_find[48] = "";
Json g_roster;
std::string g_roster_for, g_roster_error;
Json g_clips;
std::string g_clips_for, g_clips_error;
bool g_clips_busy = false;
std::wstring g_playing;
bool g_start = false;

std::wstring Work() { return (fs::path(::mm::g_game) / L"Mods" / L".convert" / L"ra_calls").wstring(); }

std::string RowKey(const Json& r) {
  const std::string k = r["key"].Str();
  return k.empty() ? r["number"].Str() : k;
}

void AskRoster() {
  const std::wstring src = disc_list::PathFor(g_from);
  const std::string want = g_from + "|" + Utf8(src);
  if (g_from.empty() || src.empty() || g_roster_for == want || Busy() || !ConvertersReady()) return;
  g_roster_for = want;
  g_roster = Json();
  g_roster_error.clear();
  std::vector<std::wstring> args = {L"list", L"--game", Wide(g_from), L"--src", src, L"--pac11", (fs::path(::mm::g_game) / L"pac").wstring(),
                                    L"--svrmod", SvrmodExe()};
  RunToolJson(L"superstar_port.py", args, [want](int code, const std::string& out) {
    if (g_roster_for != want) return;
    Json j;
    if (code == 0 && ParseJson(out, j) && j.type == Json::Type::kArray) g_roster = std::move(j);
    else g_roster_error = "That game's superstars could not be read (the log has the details).";
  });
}

void AskClips() {
  const std::wstring src = disc_list::PathFor(g_from);
  const std::string want = g_from + "|" + std::to_string(g_id);
  if (g_from.empty() || g_id <= 0 || src.empty() || g_clips_for == want || Busy() || !ConvertersReady()) return;
  std::string name;  // (WWE '12 finds its calls by the name, as 2011)
  for (const auto& r : g_roster.items)
    if (std::atoi(RowKey(r).c_str()) == g_id) name = r["name"].Str();
  if (name.empty() && g_roster.items.empty() && g_roster_error.empty()) return;  // (the roster first)
  g_clips_for = want;
  g_clips = Json();
  g_clips_error.clear();
  g_clips_busy = true;
  RunToolJson(L"ra_calls.py", {L"list", L"--game", Wide(g_from), L"--src", src, L"--id", std::to_wstring(g_id), L"--work", Work(), L"--svrmod", SvrmodExe(), L"--name", Wide(name)},
              [want](int code, const std::string& out) {
                if (g_clips_for != want) return;
                g_clips_busy = false;
                Json j;
                if (code == 0 && ParseJson(out, j) && j["ok"].Truthy()) {
                  g_clips = j["clips"];
                  // the shortest first: a name alone is the short one
                  std::stable_sort(g_clips.items.begin(), g_clips.items.end(), [](const Json& a, const Json& b) { return a["seconds"].n < b["seconds"].n; });
                  Log("announcer calls: " + std::to_string(g_clips.items.size()) + " clips for " + want);
                } else {
                  g_clips_error = ParseJson(out, j) && !j["error"].Str().empty() ? j["error"].Str() : "The calls could not be read (the log has the details).";
                }
              });
}



}  // namespace

void Open(const std::string& game_hint, int id_hint) {
  g_want_open = true;
  for (const char* g : kGames)
    if (game_hint == g && !disc_list::PathFor(g).empty() && id_hint > 0) g_from = g, g_id = id_hint;
}

bool Draw(std::wstring& file) {
  if (g_want_open) ImGui::OpenPopup("Announcer call from another game"), g_want_open = false, g_open = true;
  bool chosen = false;
  ImGui::SetNextWindowSize(ImVec2(640 * g_scale, 560 * g_scale), ImGuiCond_Appearing);
  if (!ImGui::BeginPopupModal("Announcer call from another game", &g_open)) return false;
  ImGui::PushTextWrapPos(0);
  ImGui::TextDisabled("The ring announcer saying a superstar's name, from one of your other games. It plays when the announcer calls your superstar.");
  ImGui::PopTextWrapPos();
  ImGui::Spacing();
  // the game
  int have = 0;
  for (const char* g : kGames) {
    if (disc_list::PathFor(g).empty()) continue;
    const disc_list::Game* info = disc_list::GameByKey(g);
    if (have++) ImGui::SameLine();
    const bool on = g_from == g;
    if (on) PushAccent();
    if (ImGui::Button(info ? info->name : g)) {
      if (!on) g_from = g, g_id = -1, g_find[0] = 0;
    }
    if (on) PopAccent();
  }
  if (!have) {
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted("None of the games this works with has its disc set. Add WWE '12, WWE '13, WWE 2K16 or WWE 2K17 under My game discs first.");
    ImGui::PopTextWrapPos();
    if (ImGui::Button("Close")) ImGui::CloseCurrentPopup(), g_open = false;
    ImGui::EndPopup();
    return false;
  }
  if (g_from.empty()) {
    ImGui::TextDisabled("Pick the game.");
    ImGui::EndPopup();
    return false;
  }
  // the superstar
  AskRoster();
  ImGui::SetNextItemWidth(260 * g_scale);
  ImGui::InputTextWithHint("##find", "find a superstar", g_find, sizeof g_find);
  ImGui::BeginChild("roster", ImVec2(250 * g_scale, 330 * g_scale), true);
  if (!g_roster_error.empty()) {
    ImGui::TextWrapped("%s", g_roster_error.c_str());
  } else if (g_roster.items.empty()) {
    ImGui::TextDisabled("Reading the game's superstars ...");
  } else {
    const std::string f = Lower(g_find);
    for (const auto& r : g_roster.items) {
      const std::string name = r["name"].Str();
      const int id = std::atoi(RowKey(r).c_str());
      if (name.empty() || id <= 0 || (!f.empty() && Lower(name).find(f) == std::string::npos)) continue;
      if (ImGui::Selectable((name + "##" + std::to_string(id)).c_str(), g_id == id)) g_id = id;
    }
  }
  ImGui::EndChild();
  ImGui::SameLine();
  // their calls
  ImGui::BeginChild("clips", ImVec2(0, 330 * g_scale), true);
  if (g_id <= 0) {
    ImGui::TextDisabled("Pick the superstar.");
  } else {
    AskClips();
    if (!g_clips_error.empty()) {
      ImGui::TextWrapped("%s", g_clips_error.c_str());
    } else if (g_clips_busy || g_clips_for != g_from + "|" + std::to_string(g_id)) {
      ImGui::TextDisabled("Reading their calls from the disc ...");
    } else if (g_clips.items.empty()) {
      ImGui::TextWrapped("The game has no announcer call for this superstar.");
    } else {
      ImGui::PushTextWrapPos(0);
      ImGui::TextDisabled("Their calls, the shortest first. Where the game's files don't say which is which: listen, and take the one that is just the name.");
      ImGui::PopTextWrapPos();
      int n = 0;
      for (const auto& c : g_clips.items) {
        const std::wstring wav = Wide(c["wav"].Str());
        if (wav.empty()) continue;
        ImGui::PushID(n++);
        const bool playing = g_playing == wav && (g_start || audio_out::Playing());
        if (ImGui::Button(playing ? "Stop" : "Listen", ImVec2(70 * g_scale, 0))) {
          if (playing) audio_out::Pause(), g_start = false;
          else audio_out::Load(wav), g_playing = wav, g_start = true;
        }
        ImGui::SameLine();
        ImGui::Text("%.1f s", c["seconds"].n);
        ImGui::SameLine(150 * g_scale);
        if (ImGui::Button("Use this one")) {
          // a copy with a name of its own: the work folder's clips are made again for another superstar
          std::error_code ec;
          const fs::path keep = fs::path(Work()) / L"chosen" / Wide(g_from + "_" + std::to_string(g_id) + "_" + std::to_string(c["stream"].Int(0)) + ".wav");
          fs::create_directories(keep.parent_path(), ec);
          fs::copy_file(wav, keep, fs::copy_options::overwrite_existing, ec);
          if (!ec) file = keep.wstring(), chosen = true;
          else Status("The clip could not be copied.");
        }
        if (const std::string what = c["what"].Str(); !what.empty()) {  // (WWE '12 names its calls)
          ImGui::SameLine();
          ImGui::TextDisabled("%s", what.c_str());
        }
        ImGui::PopID();
      }
    }
  }
  ImGui::EndChild();
  if (g_start && audio_out::State() == 1) audio_out::Play(0), g_start = false;
  else if (g_start && audio_out::State() == -1) g_start = false;
  if (ImGui::Button("Close") || chosen) {
    audio_out::Pause();
    ImGui::CloseCurrentPopup(), g_open = false;
  }
  ImGui::EndPopup();
  return chosen;
}

}  // namespace call_pick
}  // namespace mm
