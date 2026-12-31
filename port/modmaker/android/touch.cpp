// The Mod Maker on Android: touch (touch.h, shell.h). Every page is written for a mouse: click, drag, right-drag,
// wheel, hover, Ctrl+click. Here the fingers become that mouse, in one place for all pages:
//   one finger, tap                 left click
//   one finger, drag up / down      scrolls the list under it (with a glide), unless it began on a 3D view or a
//                                   scrollbar; a drag sideways, or where nothing scrolls, is a left drag (sliders,
//                                   handles, the views' orbit)
//   one finger, held still          right click where it is held (context menus); the hover tooltip shows meanwhile
//   two fingers, moved together     right drag (the views' pan)
//   two fingers, pinched            wheel (the views' zoom, zoomable pictures)
//   the Ctrl switch (screen edge)   Ctrl held: multi-select, typing a slider's value
#include "touch.h"

#include <SDL3/SDL.h>

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "imgui.h"
#include "imgui_internal.h"
#include "shell.h"

namespace mm {
extern float g_status_keep, g_status_text_end;  // (app.cpp's status line)
}
namespace mm::android {
namespace {

enum class Mode { kNone, kPress, kDrag, kScroll, kTwo, kSpent };

struct Finger {
  SDL_FingerID id;
  ImVec2 pos;
};

float g_ui = 1;
bool g_ctrl_hidden = false;
std::vector<Finger> g_fingers;
Mode g_mode = Mode::kNone;
ImVec2 g_down_pos;             // where the first finger went down
double g_down_time = 0;
bool g_cancel_tap = false;     // let go of the pressed item without a click, before the next frame
bool g_right_up_next = false;  // a long press's right button comes up one frame after it went down
int g_hide_in = 0;             // frames until the "mouse" leaves the screen (no hover stays behind a finger)
ImGuiID g_scroll_window = 0;   // the window a scroll moves
float g_glide = 0;             // px / s, after the finger left
float g_last_dy = 0;
double g_last_move = 0;
ImVec2 g_two_centre;
float g_two_dist = 0;
int g_takes_drag_frame = -10;  // TouchItemTakesDrag: the frame it was last said
bool g_ctrl = false;

double Now() { return double(SDL_GetTicksNS()) / 1e9; }
float Slop() { return 10.0f * g_ui; }

ImVec2 EventPos(const SDL_TouchFingerEvent& f) {
  const ImVec2 size = ImGui::GetIO().DisplaySize;  // (finger positions come as 0..1 of the window)
  return ImVec2(f.x * size.x, f.y * size.y + ViewShift());
}

Finger* Find(SDL_FingerID id) {
  for (Finger& f : g_fingers)
    if (f.id == id) return &f;
  return nullptr;
}

void MouseAt(ImVec2 p) {
  ImGuiIO& io = ImGui::GetIO();
  io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
  io.AddMousePosEvent(p.x, p.y);
}

void Button(int button, bool down) {
  ImGuiIO& io = ImGui::GetIO();
  io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
  io.AddMouseButtonEvent(button, down);
}

// The window under the finger that can scroll up / down (itself or the nearest parent that can).
ImGuiWindow* ScrollableUnder() {
  ImGuiContext& g = *GImGui;
  for (ImGuiWindow* w = g.HoveredWindow; w; w = w->ParentWindow) {
    if (w->ScrollMax.y > 0 && !(w->Flags & ImGuiWindowFlags_NoScrollWithMouse)) return w;
    if (!(w->Flags & ImGuiWindowFlags_ChildWindow)) break;
  }
  return nullptr;
}

bool ActiveIsScrollbar() {
  ImGuiContext& g = *GImGui;
  if (!g.ActiveId || !g.ActiveIdWindow) return false;
  return g.ActiveId == ImGui::GetWindowScrollbarID(g.ActiveIdWindow, ImGuiAxis_Y) ||
         g.ActiveId == ImGui::GetWindowScrollbarID(g.ActiveIdWindow, ImGuiAxis_X);
}

ImGuiWindow* WindowById(ImGuiID id) {
  return id ? ImGui::FindWindowByID(id) : nullptr;
}

void TwoState(ImVec2& centre, float& dist) {
  const ImVec2 a = g_fingers[0].pos, b = g_fingers[1].pos;
  centre = ImVec2((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
  dist = std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y));
}

}  // namespace

void TouchInit(float ui_scale) {
  g_ui = ui_scale > 0 ? ui_scale : 1;
  g_status_keep = 72 * g_ui;  // (the status line keeps this much free before its chips: the Ctrl switch's place)
}
void TouchHideCtrl(bool hide) { g_ctrl_hidden = hide; }

void TouchItemTakesDrag() {
  if (ImGui::IsItemActive() || ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem))
    g_takes_drag_frame = ImGui::GetFrameCount();
}

bool CtrlHeld() { return g_ctrl; }

// ---- test aid: finger tracks from a file, fed into TouchEvent exactly as SDL's own finger events are (two fingers
// can't be sent from a PC over adb). <app files>/modmaker/test_touch.txt, looked for about once a second, removed
// when read; each line "<ms> <finger> <down|move|up> <x> <y>", x and y as 0..1 of the screen, times from the
// moment the file is read. A real hand on the phone is the last word on gestures; this shows the handler's part.
struct TestStep {
  double at;
  int finger, kind;  // 0 down, 1 move, 2 up
  float x, y;
};
std::vector<TestStep> g_test_steps;
size_t g_test_next = 0;
double g_test_start = 0;

void TestTracks() {
  if (g_test_next >= g_test_steps.size()) {
    static double looked = -10;
    if (Now() - looked < 1.0) return;
    looked = Now();
    const std::string file = OwnFolder() + "/test_touch.txt";
    FILE* f = std::fopen(file.c_str(), "rb");
    if (!f) return;
    g_test_steps.clear(), g_test_next = 0;
    char line[160];
    while (std::fgets(line, sizeof line, f)) {
      TestStep st = {};
      char kind[16] = "";
      double ms = 0;
      if (std::sscanf(line, "%lf %d %15s %f %f", &ms, &st.finger, kind, &st.x, &st.y) != 5) continue;
      st.at = ms / 1000.0;
      st.kind = kind[0] == 'd' ? 0 : kind[0] == 'u' ? 2 : 1;
      g_test_steps.push_back(st);
    }
    std::fclose(f);
    std::remove(file.c_str());
    g_test_start = Now();
    SDL_Log("test: %d finger steps read", int(g_test_steps.size()));
  }
  const double t = Now() - g_test_start;
  while (g_test_next < g_test_steps.size() && g_test_steps[g_test_next].at <= t) {
    const TestStep& st = g_test_steps[g_test_next++];
    SDL_Event ev = {};
    ev.type = st.kind == 0 ? SDL_EVENT_FINGER_DOWN : st.kind == 2 ? SDL_EVENT_FINGER_UP : SDL_EVENT_FINGER_MOTION;
    ev.tfinger.fingerID = SDL_FingerID(1000 + st.finger);
    ev.tfinger.x = st.x, ev.tfinger.y = st.y;
    TouchEvent(ev);
    if (g_test_next == g_test_steps.size()) SDL_Log("test: finger steps done");
  }
}

bool TouchBusy() {
  return !g_fingers.empty() || std::fabs(g_glide) > 1 || g_hide_in > 0 || g_right_up_next || g_test_next < g_test_steps.size();
}

void TouchCancel() {
  if (g_mode == Mode::kPress || g_mode == Mode::kDrag) g_cancel_tap = true, Button(0, false);
  if (g_mode == Mode::kTwo) Button(1, false);
  g_fingers.clear();
  g_mode = Mode::kNone;
  g_glide = 0;
  g_hide_in = 1;
}

void HintDone();  // (below, with the hint)
bool TouchEvent(const SDL_Event& ev) {
  switch (ev.type) {
    case SDL_EVENT_FINGER_DOWN: {
      const ImVec2 p = EventPos(ev.tfinger);
      if (Find(ev.tfinger.fingerID)) return true;
      g_fingers.push_back({ev.tfinger.fingerID, p});
      g_glide = 0;
      g_hide_in = 0;
      if (g_fingers.size() == 1) {
        g_mode = Mode::kPress;
        g_down_pos = p;
        g_down_time = Now();
        MouseAt(p);
        Button(0, true);
      } else if (g_fingers.size() == 2 && g_mode != Mode::kSpent) {
        // A second finger: what the first began is dropped without a click, and both become the right button.
        // (the left button is let go of away from everything: a 3D view picks what is under a release - seen on the
        // A51, 30 Dec 2026: starting to turn the view with two fingers selected the ring)
        if (g_mode == Mode::kPress || g_mode == Mode::kDrag) {
          g_cancel_tap = true;
          ImGui::GetIO().AddMousePosEvent(-FLT_MAX, -FLT_MAX);
          Button(0, false);
        }
        g_mode = Mode::kTwo;
        HintDone();  // (they found the two-finger move: the hint has done its work)
        TwoState(g_two_centre, g_two_dist);
        MouseAt(g_two_centre);
        Button(1, true);
      }
      return true;
    }
    case SDL_EVENT_FINGER_MOTION: {
      Finger* f = Find(ev.tfinger.fingerID);
      if (!f) return true;
      const ImVec2 before = f->pos;
      f->pos = EventPos(ev.tfinger);
      if (g_mode == Mode::kPress && f == &g_fingers[0]) {
        const float dx = f->pos.x - g_down_pos.x, dy = f->pos.y - g_down_pos.y;
        if (std::fabs(dx) > Slop() || std::fabs(dy) > Slop()) {
          ImGuiWindow* w = ScrollableUnder();
          const bool view = ImGui::GetFrameCount() - g_takes_drag_frame <= 1;
          if (w && !view && !ActiveIsScrollbar() && std::fabs(dy) > std::fabs(dx) * 1.2f) {
            g_mode = Mode::kScroll;
            g_scroll_window = w->ID;
            g_cancel_tap = true;
            Button(0, false);
            g_last_move = Now();
          } else {
            g_mode = Mode::kDrag;
          }
        }
      }
      if (g_mode == Mode::kDrag && f == &g_fingers[0]) {
        MouseAt(f->pos);
      } else if (g_mode == Mode::kScroll && f == &g_fingers[0]) {
        const float dy = f->pos.y - before.y;
        if (ImGuiWindow* w = WindowById(g_scroll_window)) ImGui::SetScrollY(w, w->Scroll.y - dy);
        const double now = Now();
        const double dt = now - g_last_move;
        if (dt > 0.001) g_last_dy = float(dy / dt), g_last_move = now;
      } else if (g_mode == Mode::kTwo && g_fingers.size() >= 2) {
        ImVec2 centre;
        float dist;
        TwoState(centre, dist);
        const float moved = std::fabs(centre.x - g_two_centre.x) + std::fabs(centre.y - g_two_centre.y);
        const float pinched = dist - g_two_dist;
        // (one of the two at a time: a pinch never also pans, a pan never also zooms)
        if (std::fabs(pinched) > moved && std::fabs(pinched) > 2.0f * g_ui) {
          ImGui::GetIO().AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
          ImGui::GetIO().AddMouseWheelEvent(0, pinched / (40.0f * g_ui));
          g_two_dist = dist;
        } else if (moved > 0) {
          MouseAt(centre);
          g_two_centre = centre;
        }
      }
      return true;
    }
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED: {
      Finger* f = Find(ev.tfinger.fingerID);
      if (!f) return true;
      const bool first = f == &g_fingers[0];
      g_fingers.erase(g_fingers.begin() + (f - g_fingers.data()));
      if (g_mode == Mode::kTwo) {
        Button(1, false);
        g_mode = g_fingers.empty() ? Mode::kNone : Mode::kSpent;  // (the finger left over does nothing more)
      } else if (first) {
        if (g_mode == Mode::kPress || g_mode == Mode::kDrag) {
          if (ev.type == SDL_EVENT_FINGER_CANCELED) g_cancel_tap = true;
          Button(0, false);
        } else if (g_mode == Mode::kScroll) {
          g_glide = Now() - g_last_move < 0.08 ? g_last_dy : 0;
        }
        g_mode = g_fingers.empty() ? Mode::kNone : Mode::kSpent;
      }
      if (g_fingers.empty()) g_mode = Mode::kNone, g_hide_in = 2;
      return true;
    }
    default:
      return false;
  }
}

void TouchBeforeFrame() {
  TestTracks();
  ImGuiIO& io = ImGui::GetIO();
  ImGuiContext& g = *GImGui;
  if (g_cancel_tap) {
    // (the button's release is already queued: with no active item it presses nothing)
    ImGui::ClearActiveID();
    g_cancel_tap = false;
  }
  if (g_right_up_next) {
    Button(1, false);
    g_right_up_next = false;
  }
  // Held still for half a second: a right click there. Not while text is being edited (Android's own long press
  // belongs to the text field) and not on a 3D view, where holding still is part of orbiting.
  if (g_mode == Mode::kPress && Now() - g_down_time > 0.5 && !io.WantTextInput &&
      ImGui::GetFrameCount() - g_takes_drag_frame > 1) {
    ImGui::ClearActiveID();
    Button(0, false);
    Button(1, true);
    g_right_up_next = true;
    g_mode = Mode::kSpent;
  }
  if (std::fabs(g_glide) > 1) {
    if (ImGuiWindow* w = WindowById(g_scroll_window)) {
      const float y = w->Scroll.y - g_glide * io.DeltaTime;
      ImGui::SetScrollY(w, y);
      if (y <= 0 || y >= w->ScrollMax.y) g_glide = 0;
    } else {
      g_glide = 0;
    }
    g_glide *= std::pow(0.05f, io.DeltaTime);  // (to a twentieth in a second)
  }
  if (g_hide_in > 0 && --g_hide_in == 0 && g_fingers.empty() && !g.ActiveId) {
    io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
    io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
  }
  io.AddKeyEvent(ImGuiMod_Ctrl, g_ctrl);
}

// The first-time hint over a 3D view (the user on the Fold, 30 Dec 2026: "when i tap it just selects the thing
// instead of panning. oh i see 2 fingers are needed"). Shown until the first two-finger move, on any 3D view, and
// never again after that: a small file in the app's folder remembers.
int g_hint = -1;  // -1 not looked yet, 0 to show, 1 done
std::string HintFile() { return OwnFolder() + "/hint_3d_done"; }
void HintDone() {
  if (g_hint == 1) return;
  g_hint = 1;
  if (FILE* f = std::fopen(HintFile().c_str(), "wb")) std::fclose(f);
}
void DrawHint() {
  if (g_hint < 0) {
    FILE* f = std::fopen(HintFile().c_str(), "rb");
    g_hint = f ? 1 : 0;
    if (f) std::fclose(f);
  }
  float r[4];
  if (g_hint != 0 || !View3dOnScreen(r)) return;
  // (near the view's top, under the two lines the arena editor writes there: at the bottom it lay over the views'
  // own buttons - Reset view, Pause, the damage slider - until two fingers had been used once; seen 31 Dec 2026)
  ImGui::SetNextWindowPos(ImVec2((r[0] + r[2]) / 2, r[1] + 52 * g_ui), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
  ImGui::SetNextWindowBgAlpha(0.88f);
  if (ImGui::Begin("##mm_touch_hint", nullptr,
                   ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoInputs |
                       ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_AlwaysAutoResize))
    ImGui::TextUnformatted("One finger: select.   Two fingers: turn.   Pinch: zoom.");
  ImGui::End();
}

void TouchDrawOverlay() {
  DrawHint();
  // The Ctrl switch: a small button in the status line's empty middle (seen on the A51, 30 Dec 2026: at the right
  // edge above the status line it covered the page's lower right corner). Lit while on; it stays on until tapped
  // again, so a list can be multi-selected with one hand.
  // Its place is the gap the status line keeps free before its chips (g_status_text_end), so the status text and
  // the switch never share a spot (seen on the A51: a long "Saved ..." line ran under it); and it is not drawn
  // over a question such as "Leave the Mod Maker?".
  if (g_ctrl_hidden) return;
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  const float w = 56 * g_ui, h = 24 * g_ui;
  const float x = g_status_text_end > 0 ? g_status_text_end + 8 * g_ui : vp->WorkPos.x + vp->WorkSize.x * 0.60f;
  ImGui::SetNextWindowPos(ImVec2(x, vp->WorkPos.y + vp->WorkSize.y - h - 3 * g_ui));
  ImGui::SetNextWindowBgAlpha(0.6f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  if (ImGui::Begin("##mm_touch_ctrl", nullptr,
                   ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                       ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_AlwaysAutoResize)) {
    if (g_ctrl) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
    const bool was = g_ctrl;
    if (ImGui::Button("Ctrl", ImVec2(w, h))) g_ctrl = !g_ctrl;
    if (was) ImGui::PopStyleColor();
  }
  ImGui::End();
  ImGui::PopStyleVar();
}

}  // namespace mm::android
