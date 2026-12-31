// The Mod Maker on Android: the shell (shell.h). SDL3 window with an OpenGL ES 3 context, Dear ImGui on its SDL3 and
// OpenGL backends, the frame loop, the posted-message queue, pictures as GL textures and the small Win32 stand-ins
// of compat/windows.h. Touch is in touch.cpp.
#include "shell.h"

#include <GLES3/gl3.h>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <jni.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <thread>
#include <vector>

#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include "imgui_impl_sdl3.h"

#include "d3d11.h"  // (compat/)
#include "d3d11_gles.h"
#include "touch.h"

namespace mm::android {
namespace {

SDL_Window* g_window = nullptr;
SDL_GLContext g_gl = nullptr;
std::thread::id g_ui_thread;

struct Posted {
  unsigned msg;
  uintptr_t w;
  intptr_t l;
};
std::mutex g_post_mutex;
std::vector<Posted> g_posted;
Uint32 g_wake_event = 0;

// (a picture let go of on another thread: its GL texture is deleted on the UI thread, where the context is)
std::mutex g_dead_mutex;
std::vector<unsigned> g_dead_textures;

void DeleteDeadTextures() {
  std::vector<unsigned> dead;
  {
    std::lock_guard lock(g_dead_mutex);
    dead.swap(g_dead_textures);
  }
  if (!dead.empty()) glDeleteTextures(GLsizei(dead.size()), dead.data());
}

// A static void method of the activity (ModMakerActivity.java) with no arguments.
void CallActivity(const char* method) {
  JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
  jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
  if (!env || !activity) return;
  jclass cls = env->GetObjectClass(activity);
  if (jmethodID id = env->GetMethodID(cls, method, "()V")) env->CallVoidMethod(activity, id);
  if (env->ExceptionCheck()) env->ExceptionClear();
  env->DeleteLocalRef(cls);
  env->DeleteLocalRef(activity);
}

bool g_game_hint = false;

// (at start and on coming to the front; one small folder listing on FUSE)
void LookForRunningGame() {
  namespace fs = std::filesystem;
  const std::string game = GameFolder();
  if (game.empty()) return;
  std::error_code ec;
  fs::file_time_type newest{};
  bool any = false;
  for (fs::directory_iterator it(game + "/logs", ec), end; !ec && it != end; it.increment(ec)) {
    const std::string name = it->path().filename().string();
    if (name.rfind("svr2011_", 0) != 0 || it->path().extension() != ".log") continue;
    std::error_code e2;
    const auto t = it->last_write_time(e2);  // (the newest by time: test runs write numbered logs there too)
    if (!e2 && (!any || t > newest)) newest = t, any = true;
  }
  if (!any) return;
  const auto age = fs::file_time_type::clock::now() - newest;
  if (age < std::chrono::seconds(20)) g_game_hint = true;
}

float UiScale() {
  // Android's density (1 = 160 dpi). The pages are laid out for a 17 px font at 96 dpi on a desk; a phone is held
  // closer, so less than the full density, but never so small that a finger misses a row.
  const float density = g_window ? SDL_GetWindowDisplayScale(g_window) : 1.0f;
  float scale = (density > 0 ? density : 1.0f) * 0.8f;
  // The pages need about 1180 units across (seen on the A51, 30 Dec 2026: at 0.8 of the density the top bar's
  // buttons lay over each other on a 2400 pixel wide screen), so the scale is also held to the screen's width.
  int pw = 0, ph = 0;
  if (g_window && SDL_GetWindowSizeInPixels(g_window, &pw, &ph) && pw > ph && pw > 0) {
    const float fit = float(pw) / 1180.0f;
    if (fit < scale) scale = fit;
  }
  if (scale < 1.0f) scale = 1.0f;
  if (scale > 3.0f) scale = 3.0f;
  return scale;
}

const Hooks* g_hooks = nullptr;
bool g_running = true, g_background = false;
int g_idle_frames = 0;
int g_modal_depth = 0;
float g_scale_used = 1;

// The keyboard covers the lower half of a phone held sideways and the window is not resized for it (a resized
// window is too low for the pages: the field being typed in lost its place and the keyboard closed again). So
// while a text field is typed in, the whole picture is drawn shifted up until the field sits in the upper part of
// the screen; touches are shifted the same way (touch.cpp).
float g_view_shift = 0, g_ime_y = 0;
ImVec4 g_view3d;  // (where a 3D view was drawn last, and in which frame)
int g_view3d_frame = -10;
bool g_ime_wanted = false;
void (*g_backend_ime)(ImGuiContext*, ImGuiViewport*, ImGuiPlatformImeData*) = nullptr;
void ImeData(ImGuiContext* ctx, ImGuiViewport* vp, ImGuiPlatformImeData* data) {
  g_ime_wanted = data->WantVisible || data->WantTextInput;
  if (g_ime_wanted) g_ime_y = data->InputPos.y;
  if (g_backend_ime) g_backend_ime(ctx, vp, data);
}
// (after the SDL backend is set up for a context: its own handler is kept and called)
void HookIme() {
  ImGuiPlatformIO& pio = ImGui::GetPlatformIO();
  if (pio.Platform_SetImeDataFn == ImeData) return;
  g_backend_ime = pio.Platform_SetImeDataFn;
  pio.Platform_SetImeDataFn = ImeData;
}

// One turn of the loop: events, posted messages, one frame drawn by `draw`. Used by Run and by RunModal (a dialog
// that answers before its caller goes on, drawn in an ImGui context of its own).
void Step(const std::function<void()>& draw) {
  ImGuiIO& io = ImGui::GetIO();
  // Nothing moved for a while: sleep on the event queue instead of drawing the same frame 60 times a second.
  SDL_Event ev;
  bool got = g_background || g_idle_frames > 3 ? SDL_WaitEventTimeout(&ev, g_background ? 1000 : 250) : SDL_PollEvent(&ev);
  while (got) {
    g_idle_frames = 0;
    switch (ev.type) {
      case SDL_EVENT_QUIT:
        g_running = false;
        break;
      case SDL_EVENT_WILL_ENTER_BACKGROUND:
        g_background = true;
        TouchCancel();
        break;
      case SDL_EVENT_DID_ENTER_FOREGROUND:
        g_background = false;
        LookForRunningGame();
        break;
      case SDL_EVENT_DROP_FILE:
        // (not while a dialog is open: the page under it is in the middle of a call)
        if (ev.drop.data && g_hooks && g_hooks->open_file && !g_modal_depth) g_hooks->open_file(ev.drop.data);
        break;
      case SDL_EVENT_KEY_DOWN:
        if (ev.key.key == SDLK_AC_BACK) {
          // Back: closes the open popup, text field or dialog first (Escape), else asks to leave.
          if (g_modal_depth || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel) ||
              io.WantTextInput) {
            io.AddKeyEvent(ImGuiKey_Escape, true);
            io.AddKeyEvent(ImGuiKey_Escape, false);
          } else if (!g_hooks || !g_hooks->may_close || g_hooks->may_close()) {
            g_running = false;
          }
          break;
        }
        [[fallthrough]];
      default:
        if (!TouchEvent(ev)) ImGui_ImplSDL3_ProcessEvent(&ev);
    }
    got = SDL_PollEvent(&ev);
  }
  if (g_background) return;

  // (posted messages wait while a dialog is open: their handlers belong to the page framework's frame)
  if (!g_modal_depth) {
    std::vector<Posted> posted;
    {
      std::lock_guard lock(g_post_mutex);
      posted.swap(g_posted);
    }
    if (g_hooks && g_hooks->message)
      for (const Posted& p : posted) g_hooks->message(p.msg, p.w, p.l);
    if (!posted.empty()) g_idle_frames = 0;
  }

  TouchBeforeFrame();
  ImGui_ImplOpenGL3_NewFrame();
  ImGui_ImplSDL3_NewFrame();
  ImGui::NewFrame();
  if (draw) draw();
  TouchDrawOverlay();
  ImGui::Render();

  int w = 0, h = 0;
  SDL_GetWindowSizeInPixels(g_window, &w, &h);
  {
    const bool typing = g_ime_wanted && io.WantTextInput;
    const float want = typing ? g_ime_y - float(h) * 0.16f : 0;
    g_view_shift = want > 0 ? (want < float(h) * 0.7f ? want : float(h) * 0.7f) : 0;
    ImGui::GetDrawData()->DisplayPos.y += g_view_shift;
  }
  // (a 3D view's picture is named by its view's address, as for Direct3D: the GL texture's name is put in its place)
  for (ImDrawList* list : ImGui::GetDrawData()->CmdLists)
    for (ImDrawCmd& cmd : list->CmdBuffer)
      if (!cmd.TexRef._TexData) {
        const ImTextureID id = cmd.TexRef._TexID;
        if (const unsigned gl = mm::d3d::TextureOfAddress(id)) {
          // (a big render target on the screen is a 3D view: where it is, for the first-time finger hint - touch.cpp)
          if (cmd.ClipRect.z - cmd.ClipRect.x > 300 * g_scale_used && mm::d3d::AddressIsTarget(id))
            g_view3d = ImVec4(cmd.ClipRect.x, cmd.ClipRect.y - g_view_shift, cmd.ClipRect.z, cmd.ClipRect.w - g_view_shift), g_view3d_frame = ImGui::GetFrameCount();
          cmd.TexRef._TexID = ImTextureID(gl);
        }
      }
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glViewport(0, 0, w, h);
  glClearColor(0.06f, 0.06f, 0.07f, 1);
  glClear(GL_COLOR_BUFFER_BIT);
  ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
  SDL_GL_SwapWindow(g_window);
  if (!g_modal_depth) DeleteDeadTextures();  // (the frame under a dialog may still hold a picture let go of)
  // (an animation, a held finger, a text cursor or a running job keeps the frames coming)
  if (TouchBusy() || io.WantTextInput || ImGui::IsAnyItemActive()) g_idle_frames = 0;
  else ++g_idle_frames;
}

void StyleForTouch(float scale) {
  ImGui::StyleColorsDark();
  ImGuiStyle& style = ImGui::GetStyle();
  style.ScaleAllSizes(scale);
  style.TouchExtraPadding = ImVec2(4 * scale, 4 * scale);
  style.ScrollbarSize = 22 * scale;  // (wide enough to take with a thumb)
  style.GrabMinSize = 22 * scale;
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.ConfigWindowsMoveFromTitleBarOnly = true;  // (a drag on a window's body scrolls it: touch.cpp)
  io.ConfigInputTrickleEventQueue = true;       // (a tap is "move there" and "press" in two frames, as a mouse does)
}

}  // namespace

float UiScaleUsed() { return g_scale_used; }
float ViewShift() { return g_view_shift; }
bool View3dOnScreen(float rect[4]) {
  if (ImGui::GetFrameCount() - g_view3d_frame > 2 || g_modal_depth) return false;
  rect[0] = g_view3d.x, rect[1] = g_view3d.y, rect[2] = g_view3d.z, rect[3] = g_view3d.w;
  return true;
}

void RunModal(const std::function<bool()>& frame) {
  // The page that asked is in the middle of its own frame: that frame is left as it is, the dialog gets an ImGui
  // context of its own (same fonts), and the page goes on with the answer when the dialog's frame says it is done.
  ImGuiContext* outer = ImGui::GetCurrentContext();
  TouchCancel();
  ImGuiContext* inner = ImGui::CreateContext(ImGui::GetIO().Fonts);
  ImGui::SetCurrentContext(inner);
  StyleForTouch(g_scale_used);
  ImGui_ImplSDL3_InitForOpenGL(g_window, g_gl);
  HookIme();
  ImGui_ImplOpenGL3_Init("#version 300 es");
  ++g_modal_depth;
  bool open = true;
  while (open && g_running) Step([&] { open = frame(); });
  --g_modal_depth;
  TouchCancel();
  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplSDL3_Shutdown();
  ImGui::DestroyContext(inner);
  ImGui::SetCurrentContext(outer);
  // (the tap that opened the dialog ended inside it: the page's context must not think the finger is still down)
  ImGui::GetIO().ClearInputMouse();
  g_idle_frames = 0;
}

unsigned GlTexture(const ID3D11ShaderResourceView* v) { return v ? v->gl : 0; }

void DeleteTextureLater(unsigned gl) {
  if (!gl) return;
  std::lock_guard lock(g_dead_mutex);
  g_dead_textures.push_back(gl);
}

bool OnUiThreadNow() { return std::this_thread::get_id() == g_ui_thread; }

ID3D11ShaderResourceView* MakeGlTexture(const uint8_t* rgba, int width, int height) {
  if (!rgba || width <= 0 || height <= 0 || std::this_thread::get_id() != g_ui_thread) return nullptr;
  auto* v = new ID3D11ShaderResourceView;
  v->width = width, v->height = height;
  glGenTextures(1, &v->gl);
  glBindTexture(GL_TEXTURE_2D, v->gl);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
  return v;
}

std::string GameFolder() {
  const std::string dir = "/storage/emulated/0/games/WWE SmackDown vs. Raw 2011";  // (InstallActivity.kFolderName)
  std::error_code ec;
  return std::filesystem::is_directory(dir, ec) ? dir : std::string();
}

std::string OwnFolder() {
  // (internal storage: not on FUSE, gone with the app - settings, the log, work files; never a mod or a save)
  const char* p = SDL_GetAndroidInternalStoragePath();
  return p ? std::string(p) + "/modmaker" : std::string();
}

std::string DownloadFolder() { return "/storage/emulated/0/Download"; }

bool StorageAllowed() { return access("/storage/emulated/0", R_OK | W_OK) == 0; }

void AskStorage() { CallActivity("askStorage"); }
void StartGameApp() { CallActivity("startGame"); }

bool PictureToPng(const std::string& in, const std::string& out) {
  JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
  jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
  if (!env || !activity) return false;
  bool ok = false;
  jclass cls = env->GetObjectClass(activity);
  if (jmethodID id = env->GetMethodID(cls, "pictureToPng", "(Ljava/lang/String;Ljava/lang/String;)Z")) {
    jstring a = env->NewStringUTF(in.c_str()), b = env->NewStringUTF(out.c_str());
    ok = env->CallBooleanMethod(activity, id, a, b) == JNI_TRUE;
    env->DeleteLocalRef(a), env->DeleteLocalRef(b);
  }
  if (env->ExceptionCheck()) env->ExceptionClear(), ok = false;
  env->DeleteLocalRef(cls);
  env->DeleteLocalRef(activity);
  return ok;
}
void Quit() { g_running = false; }

bool GameMayBeRunning() { return g_game_hint; }
void GameClosedByUser() { g_game_hint = false; }

int FreeMemoryMb() {
  FILE* f = std::fopen("/proc/meminfo", "r");
  if (!f) return 0;
  char line[160];
  long kb = 0;
  while (std::fgets(line, sizeof line, f))
    if (std::sscanf(line, "MemAvailable: %ld kB", &kb) == 1) break;
  std::fclose(f);
  return int(kb / 1024);
}

int Run(const Hooks& hooks) {
  g_ui_thread = std::this_thread::get_id();
  SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");  // (touch.cpp makes the mouse from the fingers itself)
  SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
  SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) return 1;
  g_wake_event = SDL_RegisterEvents(1);

  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);  // (the 3D views draw into their own targets with their own depth)
  g_window = SDL_CreateWindow("SvR2011 Mod Maker", 1280, 720,
                              SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY |
                                  SDL_WINDOW_FULLSCREEN);  // (full screen: SDL hides the phone's bars - a swipe from the edge shows them)
  if (!g_window) return 2;
  g_gl = SDL_GL_CreateContext(g_window);
  if (!g_gl) return 3;
  SDL_GL_MakeCurrent(g_window, g_gl);
  SDL_GL_SetSwapInterval(1);

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  const float scale = UiScale();
  g_scale_used = scale;
  StyleForTouch(scale);
  ImGuiStyle& style = ImGui::GetStyle();
  if (access("/system/fonts/Roboto-Regular.ttf", R_OK) == 0)
    io.Fonts->AddFontFromFileTTF("/system/fonts/Roboto-Regular.ttf", 17.0f * scale);
  else
    style.FontSizeBase = 17.0f * scale;

  ImGui_ImplSDL3_InitForOpenGL(g_window, g_gl);
  HookIme();
  ImGui_ImplOpenGL3_Init("#version 300 es");
  TouchInit(scale);
  LookForRunningGame();
  if (hooks.start) hooks.start();

  g_hooks = &hooks;
  while (g_running) Step(hooks.frame);
  g_hooks = nullptr;

  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplSDL3_Shutdown();
  ImGui::DestroyContext();
  SDL_GL_DestroyContext(g_gl);
  SDL_DestroyWindow(g_window);
  SDL_Quit();
  return 0;
}

}  // namespace mm::android

// ---------------------------------------------------------------- compat/windows.h, compat/d3d11.h

namespace mm::d3d {
void ViewGone(ID3D11ShaderResourceView* v);
}  // namespace mm::d3d
ID3D11ShaderResourceView::~ID3D11ShaderResourceView() {
  mm::d3d::ViewGone(this);
  if (of) {  // (a view of a device texture: the texture owns the GL name - android/d3d11_gles.cpp)
    of->Release();
    return;
  }
  mm::android::DeleteTextureLater(gl);
}

namespace mm_compat {

bool Post(UINT msg, WPARAM w, LPARAM l) {
  {
    std::lock_guard lock(mm::android::g_post_mutex);
    mm::android::g_posted.push_back({msg, w, l});
  }
  if (mm::android::g_wake_event) {  // (wakes a sleeping frame loop)
    SDL_Event ev{};
    ev.type = mm::android::g_wake_event;
    SDL_PushEvent(&ev);
  }
  return true;
}

}  // namespace mm_compat
