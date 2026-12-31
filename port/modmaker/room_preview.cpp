// The room itself is the page's own 3D view with a camera of its own (room_view.h DrawStill), so a change on the page is
// seen at once, with nothing built. The superstars are char_preview's two people in the idle, drawn into it as the entrance
// viewer draws its entrant.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "room_preview.h"

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <filesystem>
#include <vector>

#include "app.h"
#include "char_preview.h"
#include "imgui.h"
#include "room_view.h"
#include "svrfmt/room_model.h"

namespace mm::room_preview {
namespace {

using room_view::StillView;

constexpr float kPi = 3.14159265f;
constexpr float kStart = 1.2f;  // (metres from the middle: a one on one's start places, svrfmt BuildRooms)

svrfmt::RoomWorld* g_world = nullptr;  // (the page's: good for the frame it was given in)
int g_room = 0, g_given = -1;
bool g_open = false, g_focused = false;
int g_who[2] = {0, 0};  // superstar ids, left and right (kept while the program runs)
float g_key = 0;
bool g_said = false;

// what the other pages had loaded, put back when the window closes
std::wstring g_was[2];
int g_was_attire = 1;
bool g_was_gear = false;

bool g_test = false;
int g_test_who[2] = {0, 0};
StillView g_test_view = StillView::kNear;

std::wstring ChPac(int id) { return (fs::path(g_game) / L"pac" / L"ch" / (L"ch" + std::to_wstring(id) + L".pac")).wstring(); }

void Load() {
  char_preview::SetModel(ChPac(g_who[0]), g_game);
  char_preview::SetDummy(ChPac(g_who[1]));
}

void Open() {
  if (g_open) return;
  const auto& stars = Stars();
  const int first[2] = {139, 125};  // (John Cena and another the game always has)
  for (int k = 0; k < 2; ++k)
    if (!StarById(g_who[k])) g_who[k] = StarById(first[k]) ? first[k] : stars.empty() ? 0 : stars[std::min(size_t(k), stars.size() - 1)].id;
  g_open = true, g_said = false, g_key = 0;
  for (int k = 0; k < 2; ++k) g_was[k] = char_preview::ModelFile(k);
  g_was_attire = char_preview::Attire(), g_was_gear = char_preview::Gear();
  char_preview::SetAttire(1), char_preview::SetGear(false);
  Load();
  room_view::LookStill(StillView::kNear);
}

void Close() {
  if (!g_open) return;
  g_open = g_focused = false;
  char_preview::SetAttire(g_was_attire), char_preview::SetGear(g_was_gear);
  char_preview::SetModel(g_was[0], g_game);
  char_preview::SetDummy(g_was[1]);
}

// Superstar k in the scene: `view` and `proj` take the room's metres (x right, y up, z to the back wall). The game's space
// has every axis the other way round and 10 units a metre; there a man faces -z, which is the room's back wall.
void Stand(int k, ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv, int w, int h, const float view[16], const float proj[16]) {
  const float turn = (k ? 270.0f : 90.0f) * kPi / 180, s = StarScale(g_who[k]) / 10, c = std::cos(turn), n = std::sin(turn);
  const float place[16] = {-s * c, 0, s * n, 0, 0, -s, 0, 0, -s * n, 0, -s * c, 0, k ? kStart : -kStart, 0, 0, 1};
  float v[16], p[16];
  for (int i = 0; i < 4; ++i)
    for (int j = 0; j < 4; ++j) {
      v[i * 4 + j] = 0;
      for (int q = 0; q < 4; ++q) v[i * 4 + j] += place[i * 4 + q] * view[q * 4 + j];
    }
  // (the view's x turned over, and the projection's again: the superstar's light comes from the same side as in the
  // program's other views)
  std::copy(proj, proj + 16, p);
  for (int i = 0; i < 4; ++i) v[i * 4] = -v[i * 4], p[i] = -p[i];
  char_preview::RenderStanding(k, rtv, dsv, w, h, v, p, g_key + (k ? 37.0f : 0.0f));  // (not in step)
}

void Who(int k, const char* label) {
  const auto& stars = Stars();
  const StarInfo* now = StarById(g_who[k]);
  ImGui::SetNextItemWidth(220 * g_scale);
  if (!ImGui::BeginCombo(label, now ? now->name.c_str() : "(pick a superstar)", ImGuiComboFlags_HeightLarge)) return;
  for (const StarInfo& s : stars) {
    const bool on = s.id == g_who[k];
    if (ImGui::Selectable((s.name + "##" + std::to_string(s.id)).c_str(), on) && !on) g_who[k] = s.id, g_said = false, Load();
    if (on && ImGui::IsWindowAppearing()) ImGui::SetScrollHereY();
  }
  ImGui::EndCombo();
}

}  // namespace

void PageButton(svrfmt::RoomWorld& world, int room) {
  g_world = &world, g_room = room, g_given = ImGui::GetFrameCount();
  if (ImGui::Button("Preview")) Open();
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("Two superstars standing in the room, at their real size.");
  if (g_test && !g_game.empty()) {
    g_test = false;
    std::copy(g_test_who, g_test_who + 2, g_who);
    Open();
    room_view::LookStill(g_test_view);
  }
}

bool Focused() { return g_open && g_focused; }

void Draw() {
  if (!g_open) return;
  if (g_given != ImGui::GetFrameCount() || !g_world || g_room < 0 || g_room >= int(g_world->rooms.size())) return Close();
  const svrfmt::RoomSpec& r = g_world->rooms[size_t(g_room)];
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSize(ImVec2(std::min(vp->Size.x * 0.9f, 1100 * g_scale), std::min(vp->Size.y * 0.9f, 720 * g_scale)), ImGuiCond_Appearing);
  bool open = true;
  g_focused = false;
  if (ImGui::Begin(("Preview: " + r.name + "###room_preview").c_str(), &open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings)) {
    g_focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
    if (g_focused && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId) && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) open = false;
    g_key = std::fmod(g_key + ImGui::GetIO().DeltaTime * 30.0f, 1.0e5f);  // (30 keys a second)
    const bool ready[2] = {char_preview::StandingReady(0), char_preview::StandingReady(1)};
    // what stands where they do
    std::string bad;
    int more = 0;
    if (g_room == 0)
      for (const auto& o : r.objects)
        if (const std::string of = room_view::InTheWay(*g_world, g_room, o); of.find("match starts") != std::string::npos) {
          if (bad.empty()) bad = svrfmt::RoomThingName(o.file);
          else ++more;
        }
    const float below = ImGui::GetFrameHeightWithSpacing() * 2 + ImGui::GetTextLineHeightWithSpacing() + 4 * g_scale;
    const ImVec2 space = ImGui::GetContentRegionAvail(), at = ImGui::GetCursorScreenPos();
    const float w = std::max(64.0f, space.x), h = std::max(64.0f, space.y - below);
    room_view::DrawStill(*g_world, g_room, w, h,
                         [&](ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv, int tw, int th, const float* view, const float* proj) {
                           if (!ready[0] || !ready[1]) return false;
                           for (int k = 0; k < 2; ++k) Stand(k, rtv, dsv, tw, th, view, proj);
                           return true;
                         });
    if (ready[0] && ready[1]) {
      if (!std::exchange(g_said, true))
        Log("room preview: " + r.name + " with superstars " + std::to_string(g_who[0]) + " (x" + std::to_string(StarScale(g_who[0])) + ") and " +
            std::to_string(g_who[1]) + " (x" + std::to_string(StarScale(g_who[1])) + ")");
    } else {
      std::error_code ec;
      std::string t = "Loading the superstars...";
      for (int k = 0; k < 2; ++k)
        if (!ready[k] && !fs::exists(ChPac(g_who[k]), ec)) t = "The game folder has no model for this superstar. Pick another one.";
      ImGui::GetWindowDrawList()->AddText(ImVec2(at.x + 8 * g_scale, at.y + 8 * g_scale), IM_COL32(230, 230, 235, 230), t.c_str());
    }
    if (ImGui::Button("Near them")) room_view::LookStill(StillView::kNear);
    ImGui::SameLine();
    if (ImGui::Button("Whole room")) room_view::LookStill(StillView::kWhole);
    ImGui::SameLine();
    if (ImGui::Button("From above")) room_view::LookStill(StillView::kAbove);
    ImGui::SameLine(0, 24 * g_scale);
    ImGui::TextDisabled("Drag: look round   Wheel: closer   Middle button: slide");
    Who(0, "Left");
    ImGui::SameLine(0, 24 * g_scale);
    Who(1, "Right");
    if (!bad.empty()) {
      const std::string others = more ? " and " + std::to_string(more) + " more" : "";
      ImGui::TextColored(ImVec4(1, 0.6f, 0.5f, 1), "In the way where the match starts: %s%s", bad.c_str(), others.c_str());
    } else if (g_room == 0) {
      ImGui::TextDisabled("The match starts here. Room: %.1f x %.1f m, %.1f m high.", r.width, r.depth, r.height);
    } else {
      ImGui::TextDisabled("They stand in the middle; the match starts in %s. Room: %.1f x %.1f m, %.1f m high.", g_world->rooms[0].name.c_str(), r.width, r.depth, r.height);
    }
  }
  ImGui::End();
  if (!open) Close();
}

void TestOpen(const std::wstring& spec) {
  wchar_t look[16] = L"";
  g_test = std::swscanf(spec.c_str(), L"%d,%d,%15ls", &g_test_who[0], &g_test_who[1], look) >= 2;
  g_test_view = !std::wcscmp(look, L"whole") ? StillView::kWhole : !std::wcscmp(look, L"above") ? StillView::kAbove : StillView::kNear;
}

}  // namespace mm::room_preview
