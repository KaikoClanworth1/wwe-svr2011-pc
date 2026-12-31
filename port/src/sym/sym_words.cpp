// SmackDown! Shut Your Mouth's words at a match's end: "I QUIT", "TIME OUT", "DRAW", "PIN FALL" ... (LoopResult 0x138ab0, read by sym-rules).
//
// The pictures are the room set's, words/<name>.png beside its hctp.txt (tools/sym/sym_words.py makes them from the player's own disc); a set
// without them shows none. A word decides nothing and is in no sum of the step check.
//
// SYM [C]: each word is a flat plate before a camera of its own at the origin, 80 degrees across, x to the right, y down, z ahead. Six copies of it go
// their ways at once, each evenly from one key to the next (CGameDispResultModel2 0x1e2950, CGameModelAnim 0x1e2710; keys g_ReaultAnimData
// 0x397e00, a pair's 0x398000 and 0x398200):
//   3 fly in, 0 to 15, two updates behind each other: from 70 at the side, 25 ahead, 2.6 as large, see-through, to the place (-3, y, 55), solid
//   1 stands, 15 to 50;   2 slide off, 50 to 65: 30 to either side, to see-through
// One word comes from the right and stands at y -5. Of a pair the first comes from the left to y -10, the second 10 updates later from the right to y 5.
// Every plate is turned by -0.2 about x, then by 0.3 about y (RotZYX 0x119cf0; the game's quarter turn about x only undoes the plate's own bone): the
// right end is nearer and larger, the bottom edge almost level, the top edge rises to the right. Computed, NOT compared with a picture of SYM.
// OURS: on a wide screen SYM's 4:3 picture is laid in the middle of the 16:9 one, as high as it.
#include "sym.h"
#include "sym_words.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include <imgui.h>

#include <rex/logging.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/immediate_drawer.h>

#include "arena_mods.h"
#include "draw_list_shot.h"
#include "free_cam.h"
#include "match_hud.h"
#include "touch_icons.h"

namespace svr2011::sym {
namespace {

namespace fs = std::filesystem;

// The plates (YOBJ 57 to 79 of entry 50200): their left and right ends and half their height.
struct Plate {
  const char* name;
  float left, right, half;
};
constexpr Plate kPlates[] = {{"iquit", -18.94f, 18.94f, 5.45f}, {"time", -16.81f, 16.24f, 5.45f}, {"out", -10.98f, 10.98f, 5.45f},
                             {"draw", -17.61f, 18.31f, 5.45f},  {"pin", -13.70f, 13.70f, 6.43f},  {"fall", -19.85f, 19.30f, 6.43f},
                             {"ko", -9.19f, 9.19f, 6.65f},      {"give", -14.92f, 14.71f, 5.45f}, {"up", -9.28f, 9.71f, 5.45f}};
constexpr int kWords = int(std::size(kPlates));

struct Picture {
  int w = 0, h = 0;
  std::vector<uint8_t> rgba;
};
struct Going {       // (a word on its way)
  int word = 0;
  int part = 0;      // 0 alone, 1 the first of a pair, 2 the second
  int at = 0;        // updates since it began
  std::string file;  // (which picture)
};
struct Shared {
  std::mutex mutex;
  std::vector<Going> going;
  std::map<std::string, Picture> unpacked;  // -> the UI thread
  std::map<std::string, bool> asked;        // file -> it is a picture
  int64_t ticked = 0;
};
Shared& S() {  // (never destroyed: the drawer may outlive the statics)
  static Shared* s = new Shared;
  return *s;
}
int64_t NowMs() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

int WordOf(const char* name) {
  for (int k = 0; k < kWords; ++k)
    if (std::string(kPlates[k].name) == name) return k;
  return -1;
}
constexpr int LastOf(int part) { return part == 2 ? 75 : 65; }

// Reads it once a run (2 KB). -> it is there
bool Reads(const fs::path& path, const std::string& key) {
  Shared& s = S();
  std::lock_guard lock(s.mutex);
  if (const auto at = s.asked.find(key); at != s.asked.end()) return at->second;
  bool& ok = s.asked[key];
  ok = false;
  std::error_code ec;
  const uintmax_t size = fs::file_size(path, ec);
  if (ec || !size || size > 256 * 1024) return false;
  std::vector<uint8_t> bytes(static_cast<size_t>(size));
  std::ifstream in(path, std::ios::binary);
  Picture p;
  if (!in.read(reinterpret_cast<char*>(bytes.data()), std::streamsize(bytes.size())) || !svr2011::DecodePng(bytes, 1024, &p.w, &p.h, &p.rgba)) return false;
  s.unpacked[key] = std::move(p);
  return ok = true;
}

class Words final : public rex::ui::ImGuiDialog {
 public:
  Words(rex::ui::ImGuiDrawer* drawer, rex::ui::ImmediateDrawer* immediate) : ImGuiDialog(drawer), immediate_(immediate) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    static const bool shots = std::getenv("SVR2011_TEST_HUD_SHOT") != nullptr;
    std::vector<Going> going;
    {
      Shared& s = S();
      std::lock_guard lock(s.mutex);
      for (auto& [key, p] : s.unpacked)
        if (auto t = immediate_->CreateTexture(uint32_t(p.w), uint32_t(p.h), rex::ui::ImmediateTextureFilter::kLinear, false, p.rgba.data())) {
          if (shots) svr2011::ShotPictures()[t.get()] = {p.w, p.h, p.rgba};
          textures_[key] = t.release();  // (as weapon_icon.cpp: never freed)
        }
      s.unpacked.clear();
      if (NowMs() - s.ticked < 300) going = s.going;  // (no update for so long: paused, or the match is gone)
    }
    if (going.empty() || svr2011::UiHidden()) return;
    const float h = std::min(io.DisplaySize.y, io.DisplaySize.x * 9.0f / 16.0f);
    if (h <= 0.0f) return;
    for (const Going& g : going)
      if (const auto t = textures_.find(g.file); t != textures_.end()) Draw(g, reinterpret_cast<ImTextureID>(t->second), io.DisplaySize, h);
    if (going.front().at == 30) svr2011::HudShot(std::string("word ") + kPlates[going.front().word].name);
  }

 private:
  struct Key {
    float x, z, scale, alpha;
  };
  static void Draw(const Going& g, ImTextureID texture, ImVec2 display, float h) {
    const Plate& plate = kPlates[g.word];
    const float y = g.part == 0 ? -5.0f : g.part == 1 ? -10.0f : 5.0f;
    const int late = g.part == 2 ? 10 : 0;
    const Key far_off{g.part == 1 ? -70.0f : 70.0f, 25.0f, 2.6f, 0.0f}, place{-3.0f, 55.0f, 1.0f, 1.0f};
    const float zoom = h * 0.5f / (0.8390996f * 0.75f);  // (tan 40 across a 4:3 picture)
    const auto copy = [&](const Key& a, const Key& b, int from, int to) {
      if (g.at < from || g.at > to) return;
      const float t = float(g.at - from) / float(to - from);
      const auto mix = [&](float m, float n) { return m + t * (n - m); };
      const float x0 = mix(a.x, b.x), z0 = mix(a.z, b.z), scale = mix(a.scale, b.scale), alpha = mix(a.alpha, b.alpha);
      const float cx = std::cos(-0.2f), sx = std::sin(-0.2f), cy = std::cos(0.3f), sy = std::sin(0.3f);
      const auto corner = [&](float px, float py) {
        const float x = px * cy + py * sx * sy, down = py * cx, away = z0 + (py * sx * cy - px * sy) * scale;
        return ImVec2(display.x * 0.5f + (x0 + x * scale) / away * zoom, display.y * 0.5f + (y + down * scale) / away * zoom);
      };
      ImGui::GetForegroundDrawList()->AddImageQuad(texture, corner(plate.left, -plate.half), corner(plate.right, -plate.half), corner(plate.right, plate.half),
                                                   corner(plate.left, plate.half), ImVec2(0, 0), ImVec2(1, 0), ImVec2(1, 1), ImVec2(0, 1),
                                                   IM_COL32(255, 255, 255, int(std::clamp(alpha, 0.0f, 1.0f) * 255.0f + 0.5f)));
    };
    copy(place, place, late + 15, late + 50);
    for (int k = 0; k < 3; ++k) copy(far_off, place, late + 2 * k, late + 15 + 2 * k);
    copy(place, {27.0f, 55.0f, 1.0f, 0.0f}, late + 50, late + 65);
    copy(place, {-33.0f, 55.0f, 1.0f, 0.0f}, late + 50, late + 65);
  }

  rex::ui::ImmediateDrawer* immediate_;
  std::map<std::string, rex::ui::ImmediateTexture*> textures_;
};
std::atomic<bool> g_installed{false};

// The words asked for, each with its picture; empty: they can't be shown.
std::vector<Going> Finds(const char* first, const char* second) {
  const int row = RoomRow();
  if (!g_installed || !first || row < 0 || size_t(row) >= svr2011::BackstageRows().size()) return {};
  const std::string& dir = svr2011::BackstageRows()[size_t(row)].dir;
  std::vector<Going> now;
  for (const char* name : {first, second}) {
    if (!name) continue;
    const int word = WordOf(name);
    const std::string file = dir + "/words/" + name + ".png";
    if (word < 0 || !Reads(fs::path(dir) / "words" / (std::string(name) + ".png"), file)) {
      Say(fmt::format("the set has no picture for the word '{}'", name));
      return {};
    }
    now.push_back({word, !second ? 0 : name == first ? 1 : 2, 0, file});
  }
  return now;
}

}  // namespace

bool HasSymWord(const char* first, const char* second) { return !Finds(first, second).empty(); }
bool ShowSymWord(const char* first, const char* second) {
  const std::vector<Going> now = Finds(first, second);
  if (now.empty()) return false;
  Say(fmt::format("the word at the end: {}{}{}", first, second ? " " : "", second ? second : ""));
  Shared& s = S();
  std::lock_guard lock(s.mutex);
  s.going.insert(s.going.end(), now.begin(), now.end());  // (DRAW begins while TIME OUT fades)
  s.ticked = NowMs();
  return true;
}

// Once an update, the match standing still or not; not while it is paused.
void UpdateWords() {
  if (g_match_paused) return;
  Shared& s = S();
  std::lock_guard lock(s.mutex);
  s.ticked = NowMs();
  for (Going& g : s.going) ++g.at;
  std::erase_if(s.going, [](const Going& g) { return g.at > LastOf(g.part); });
}
void ForgetWords() {
  Shared& s = S();
  std::lock_guard lock(s.mutex);
  s.going.clear();
}

}  // namespace svr2011::sym

namespace svr2011 {
void InstallSymWords(rex::ui::ImGuiDrawer* drawer, rex::ui::ImmediateDrawer* immediate) {
  if (!drawer || !immediate || sym::g_installed.exchange(true)) return;
  new sym::Words(drawer, immediate);  // (lives for the whole run)
}
}  // namespace svr2011
