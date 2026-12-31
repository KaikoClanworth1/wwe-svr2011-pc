// WWE SmackDown vs. Raw 2011 - a weapon mod's own picture on the wheel under the ring (see weapon_icon.h).
//
// The wheel, a search's screen (vtable 0x82015884, made by sub_823F9C60), is drawn by sub_823F9DA0, once a frame: a call of
// sub_823F99A8(screen, place 0-7, picture 0-8, f1 how bright 0-1) for each place. Of the screen: +32 / +36 its centre and +48 / +52 its
// scale (1280 x 720, y down: 176, 572 and 1.24), +56 how far it has faded in, +5700 a scale a place, +5732 how far it is
// turned. A picture is 58 x 56, 50 from the centre, its top outwards. The game draws these flat pictures in the 16:9 middle of a wide screen.

#include "weapon_icon.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>

#include <imgui.h>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/immediate_drawer.h>

#include "generated/default/svr2011_init.h"

#include "draw_list_shot.h"
#include "free_cam.h"
#include "graphics_page.h"
#include "match_hud.h"
#include "report_page.h"
#include "touch_icons.h"
#include "weapon_mods.h"

namespace {

namespace fs = std::filesystem;

// Not for the players until it has been seen right (rows 124, 125): true turns it on for everybody. Off: no file is read, no picture
// of the game's left out.
constexpr bool kForAll = true;
bool On() {
  static const bool on = kForAll || [] {
    const char* v = std::getenv("SVR2011_TEST_WEAPON_ICON");
    return v && *v == '1';
  }();
  return on;
}

constexpr uintmax_t kMostBytes = 1024 * 1024;
constexpr int kMostSide = 512;
constexpr uint32_t kPlaces = 8;
constexpr uint32_t kScreenSize = 0x82EDC0A8;  // (-> an object: +268, +272 the flat pictures' width and height)
constexpr int64_t kShown = 100;     // ms a wheel's pictures stay without a new frame of it
constexpr int64_t kOtherWheel = 250;

struct Picture {  // (unpacked, waiting for the UI thread)
  int side = 0;
  std::vector<uint8_t> rgba;
};
struct Shown {
  uint32_t id;
  float x, y, w, h, turn, alpha;  // (x, y the middle; all parts of the 1280 x 720 picture's width / height)
};
struct State {
  std::mutex mutex;
  std::set<uint32_t> asked;              // each file once a run
  std::map<uint32_t, Picture> unpacked;  // -> the UI thread
  std::set<uint32_t> ready;              // it has a texture
  std::map<uint32_t, std::array<uint32_t, kPlaces>> places;  // screen -> its weapons
  std::vector<Shown> shown;              // the wheel's last frame
  int64_t shown_at = 0;
};
// (never destroyed: the loading thread and the drawer's end don't wait for each other)
State& S() {
  static State* s = new State;
  return *s;
}
std::atomic<float> g_display_h{720.0f};

// (the game's drawing thread's only)
std::vector<Shown> g_frame;
bool g_drew = false;  // (a place of the screen being drawn was: hidden ones of other people draw none)
uint32_t g_screen = 0;
int64_t g_screen_at = 0, g_two_until = 0;

int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
uint32_t Word(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
float Real(const uint8_t* p) {
  const uint32_t v = Word(p);
  float f;
  std::memcpy(&f, &v, 4);
  return f;
}

// Half the size, each pixel weighed by how solid it is (no dark rim from see-through pixels).
void Halve(Picture& p) {
  const int n = p.side / 2;
  std::vector<uint8_t> out(size_t(n) * n * 4);
  for (int y = 0; y < n; ++y)
    for (int x = 0; x < n; ++x) {
      uint32_t c[3] = {}, a = 0;
      for (int k = 0; k < 4; ++k) {
        const uint8_t* q = &p.rgba[(size_t(y * 2 + k / 2) * p.side + size_t(x * 2 + k % 2)) * 4];
        for (int i = 0; i < 3; ++i) c[i] += uint32_t(q[i]) * q[3];
        a += q[3];
      }
      uint8_t* o = &out[(size_t(y) * n + x) * 4];
      for (int i = 0; i < 3; ++i) o[i] = a ? uint8_t(c[i] / a) : 0;
      o[3] = uint8_t(a / 4);
    }
  p.rgba = std::move(out), p.side = n;
}

// -> why not, or null.
const char* Unpack(const fs::path& file, Picture& out) {
  std::error_code ec;
  const uintmax_t size = fs::file_size(file, ec);
  if (ec || size == 0) return "it can't be read";
  if (size > kMostBytes) return "it is over 1 MB";
  std::vector<uint8_t> bytes(static_cast<size_t>(size));
  std::ifstream f(file, std::ios::binary);
  if (!f || !f.read(reinterpret_cast<char*>(bytes.data()), std::streamsize(bytes.size()))) return "it can't be read";
  int w = 0, h = 0;
  if (!svr2011::DecodePng(bytes, kMostSide, &w, &h, &out.rgba)) return "it is no PNG of at most 512 x 512";
  if (w != h) return "it isn't square";
  out.side = w;
  // (no smaller copies are kept beside a texture: as near the size it is drawn at as halving gets, never under it)
  const int least = int(g_display_h.load() * 0.1f);
  while (out.side % 2 == 0 && out.side / 2 >= std::max(least, 32)) Halve(out);
  return nullptr;
}

void LogFailed() noexcept {
  try {
    REXLOG_WARN("[svr2011] weapons: an icon.png couldn't be loaded - the game's picture is shown");
  } catch (...) {
  }
}

class Pictures final : public rex::ui::ImGuiDialog {
 public:
  Pictures(rex::ui::ImGuiDrawer* drawer, rex::ui::ImmediateDrawer* immediate) : ImGuiDialog(drawer), immediate_(immediate) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    const float dw = io.DisplaySize.x, dh = io.DisplaySize.y;
    if (dw <= 0 || dh <= 0) return;
    const float w = std::min(dw, dh * 16.0f / 9.0f), h = w * 9.0f / 16.0f, x0 = (dw - w) * 0.5f, y0 = (dh - h) * 0.5f;
    g_display_h = h;
    std::vector<Shown> shown;
    {
      std::lock_guard lock(S().mutex);
      if (!S().unpacked.empty()) {  // (one a frame)
        const auto it = S().unpacked.begin();
        const Picture& p = it->second;
        auto t = immediate_->CreateTexture(uint32_t(p.side), uint32_t(p.side), rex::ui::ImmediateTextureFilter::kLinear, false,
                                           p.rgba.data());
        if (t) {
          if (HudShotsOn()) svr2011::ShotPictures()[t.get()] = {p.side, p.side, p.rgba};
          textures_[it->first] = t.release();  // (the drawer may be gone first at the end: never freed)
          S().ready.insert(it->first);
        }
        S().unpacked.erase(it);
      }
      if (NowMs() - S().shown_at <= kShown) shown = S().shown;
    }
    if (shown.empty()) return;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    bool full = true;
    std::string ids;
    for (const Shown& s : shown) {
      const auto t = textures_.find(s.id);
      if (t == textures_.end()) continue;
      const float c = std::cos(s.turn), n = std::sin(s.turn);
      const auto corner = [&](float a, float b) {
        const float px = a * s.w * w, py = b * s.h * h;
        return ImVec2(x0 + s.x * w + px * c - py * n, y0 + s.y * h + px * n + py * c);
      };
      dl->AddImageQuad(reinterpret_cast<ImTextureID>(t->second), corner(-0.5f, -0.5f), corner(0.5f, -0.5f), corner(0.5f, 0.5f),
                       corner(-0.5f, 0.5f), ImVec2(0, 0), ImVec2(1, 0), ImVec2(1, 1), ImVec2(0, 1),
                       IM_COL32(255, 255, 255, int(std::clamp(s.alpha, 0.0f, 1.0f) * 255.0f + 0.5f)));
      full = full && s.alpha > 0.98f;
      ids += ' ';
      for (uint32_t v = s.id; v; v /= 10) ids += char('a' + v % 10);  // (HudShot takes names that differ in digits only for one)
    }
    if (full && !ids.empty()) svr2011::HudShot("wheel pictures" + ids);
  }

 private:
  static bool HudShotsOn() {
    static const bool on = std::getenv("SVR2011_TEST_HUD_SHOT") != nullptr;
    return on;
  }
  rex::ui::ImmediateDrawer* immediate_;
  std::map<uint32_t, rex::ui::ImmediateTexture*> textures_;
};

}  // namespace

namespace svr2011 {

void InstallWeaponIcons(rex::ui::ImGuiDrawer* drawer, rex::ui::ImmediateDrawer* immediate) {
  if (On() && drawer && immediate) new Pictures(drawer, immediate);  // lives for the whole run
}

void LoadWeaponIcons(const std::vector<uint32_t>& weapons) {
  if (!On()) return;
  struct File {
    uint32_t id;
    std::string folder;  // (for the log, as weapon_mods.cpp has it: no path is made into text here)
    fs::path path;
  };
  // (nothing gets out of either part: an exception on a thread of its own would close the game)
  try {
    std::vector<File> files;
    {
      std::lock_guard lock(S().mutex);
      for (const auto& m : WeaponMods())
        if (!m.hctp && std::find(weapons.begin(), weapons.end(), uint32_t(m.id)) != weapons.end() && S().asked.insert(uint32_t(m.id)).second)
          files.push_back({uint32_t(m.id), m.folder, fs::path(m.path) / "icon.png"});
    }
    if (files.empty()) return;
    std::thread([files = std::move(files)]() noexcept {
      for (const File& f : files) try {
          std::error_code ec;
          if (!fs::exists(f.path, ec)) continue;
          Picture p;
          if (const char* why = Unpack(f.path, p)) {
            REXLOG_WARN("[svr2011] weapons: {}'s icon.png left out - {}", f.folder, why);
            continue;
          }
          REXLOG_INFO("[svr2011] weapons: {}'s own picture for the wheel ({} x {} as kept)", f.folder, p.side, p.side);
          std::lock_guard lock(S().mutex);
          S().unpacked[f.id] = std::move(p);
        } catch (...) {  // (no memory for it, say)
          LogFailed();
        }
    }).detach();
  } catch (...) {
    LogFailed();
  }
}

void WeaponIconPlace(uint32_t screen, uint32_t place, uint32_t id) {
  if (!On() || !screen || place >= kPlaces) return;
  std::lock_guard lock(S().mutex);
  auto& places = S().places;
  if (places.size() > 16 && !places.count(screen)) places.clear();  // (screens of matches past)
  places[screen][place] = id;
}

}  // namespace svr2011

REX_EXTERN(__imp__sub_823F9DA0);
REX_HOOK_RAW(sub_823F9DA0) {
  if (!On()) return __imp__sub_823F9DA0(ctx, base);
  g_frame.clear(), g_drew = false;
  __imp__sub_823F9DA0(ctx, base);
  if (!g_drew) return;  // (drawn with none of ours: ours go at once)
  std::lock_guard lock(S().mutex);
  S().shown = std::move(g_frame), S().shown_at = NowMs();
  g_frame.clear();
}

REX_EXTERN(__imp__sub_823F99A8);
REX_HOOK_RAW(sub_823F99A8) {
  if (!On()) return __imp__sub_823F99A8(ctx, base);
  const uint32_t screen = ctx.r3.u32, place = ctx.r4.u32;
  const int64_t now = NowMs();
  if (screen != g_screen) {
    if (g_screen && now - g_screen_at < kOtherWheel) g_two_until = now + kOtherWheel;  // (split play: two at once)
    g_screen = screen;
  }
  g_screen_at = now, g_drew = true;
  uint32_t id = 0;
  bool own = false;
  if (now >= g_two_until && place < kPlaces) {
    std::lock_guard lock(S().mutex);
    if (const auto at = S().places.find(screen); at != S().places.end()) id = at->second[place];
    own = id && S().ready.count(id);
  }
  const uint32_t size = Word(base + kScreenSize);
  const float w = size ? float(Word(base + size + 268)) : 0.0f, h = size ? float(Word(base + size + 272)) : 0.0f;
  // (only on the 16:9 picture the port's game always has: the game's own 640 x 480 wheel would be placed otherwise)
  if (!own || w < 1.0f || h < 1.0f || std::fabs(w * 9.0f - h * 16.0f) > 1.0f || svr2011::PauseMenuUp(base) || svr2011::GuestPagesHoldInput() || svr2011::UiHidden()) {
    __imp__sub_823F99A8(ctx, base);
    return;
  }
  const uint8_t* s = base + screen;
  const float turn = float(place) * 0.78539816f + Real(s + 5732), angle = turn - 1.57079633f, size1 = Real(s + 5700 + place * 4);
  const float sx = Real(s + 48), sy = Real(s + 52);
  g_frame.push_back({id, (Real(s + 32) + std::cos(angle) * sx * 50.0f) / w, (Real(s + 36) + std::sin(angle) * sy * 50.0f) / h,
                     58.0f * size1 * sx / w, 56.0f * size1 * sy / h, turn,
                     (float(ctx.f1.f64) * 0.7f + 0.3f) * Real(s + 56)});
}
