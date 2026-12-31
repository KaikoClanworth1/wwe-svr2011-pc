// The Mod Maker on Android: ask.h.
#include "ask.h"

#include "imgui.h"
#include "shell.h"
#include "touch.h"

namespace mm::android {

int Ask(const std::string& title, const std::string& text, const std::vector<std::string>& buttons, const char* tick, bool* ticked) {
  int answer = -1;
  bool on = ticked && *ticked;
  TouchHideCtrl(true);
  RunModal([&] {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float ui = UiScaleUsed();
    const float w = vp->Size.x < 620 * ui ? vp->Size.x * 0.94f : 580 * ui;
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x / 2, vp->Pos.y + vp->Size.y / 2), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(w, 0));
    ImGui::Begin((title + "##ask").c_str(), nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopTextWrapPos();
    if (tick) ImGui::Checkbox(tick, &on);
    ImGui::Spacing();
    for (size_t i = 0; i < buttons.size(); ++i) {
      if (i) ImGui::SameLine();
      if (ImGui::Button(buttons[i].c_str(), ImVec2(120 * ui, 0))) answer = int(i);
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) answer = int(buttons.size()) - 1;
    ImGui::End();
    return answer < 0;
  });
  TouchHideCtrl(false);
  if (ticked) *ticked = on;
  return answer < 0 ? int(buttons.size()) - 1 : answer;
}

}  // namespace mm::android
