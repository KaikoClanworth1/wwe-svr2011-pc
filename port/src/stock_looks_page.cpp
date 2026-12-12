// WWE SmackDown vs. Raw 2011 - CREATE MODES -> SUPERSTAR LOOKS (stock_looks_page.h; suggestion 0df1ea).
//
// The parts come from a Created Superstar's .cas (read only): the hair is base record 7 (0x148A6C + 7 x 72) for
// ORIGINAL, the attire's own record 168 for ATTIRE 1-3 (its block at 0x14 + attire x 0x2D8D4); the other parts are
// the attire's ring layers 0-55. A 72-byte record: +0 u16 the part (MENU record), +2 u8 its category, +24 four
// ARGB colours, one per colour band. Parts that are painted on the CAW's skin (moustaches, beards 12/13/15, masks,
// face paint) have no model and can't go on another body: listed, greyed, with the reason (stock_looks::PartUsable).
#include "stock_looks_page.h"
#include "nx_hint.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cfloat>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include <imgui.h>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/input/input_system.h>
#include <rex/logging.h>
#include <rex/system/xmemory.h>
#include <rex/ui/imgui_dialog.h>

#include "big_roster.h"
#include "stock_looks.h"
#include "superstar_mods.h"

namespace {

namespace fs = std::filesystem;
namespace sl = svr2011::stock_looks;
using Clock = std::chrono::steady_clock;

constexpr uint32_t kRecords = 0x82E407C0, kRecordSize = 260, kOwnId = 32, kName = 34;  // (the roster: test_match.cpp)
constexpr uint32_t kCasBase = 0x148A6C, kCasRec = 72, kCasBlock = 0x14, kCasBlockSize = 0x2D8D4, kCasHair = 168;
constexpr uint32_t kCasLayers = 56;
constexpr size_t kCasSize = 0x148A6C + 8 * 72;

uint32_t g_label = 0;  // guest address of "SUPERSTAR LOOKS"
rex::input::InputSystem* g_input = nullptr;
ImFont* g_menu_font = nullptr;
ImFont* g_title_font = nullptr;
std::atomic<bool> g_open_requested{false}, g_open{false}, g_wait_release{false};
std::atomic<uint8_t*> g_base{nullptr};

uint16_t Be16(const uint8_t* p) { return uint16_t(p[0] << 8 | p[1]); }
uint32_t Be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }

fs::path Game() { return rex::filesystem::GetExecutableFolder(); }
fs::path LooksFile() { return Game() / "Mods" / "StockLooks" / "looks.txt"; }

// The roster's name of id (guest memory; "" when not there).
std::string RosterName(uint8_t* base, uint32_t id) {
  if (!base) return "";
  const uint32_t index = svr2011::RosterIndex(base, id);
  if (index >= 512) return "";
  const uint8_t* r = base + svr2011::RosterEntry(kRecords, kRecordSize, index);
  if (Be16(r + kOwnId) != id) return "";
  return std::string(reinterpret_cast<const char*>(r + kName), strnlen(reinterpret_cast<const char*>(r + kName), 31));
}

struct Star {
  uint32_t id = 0;
  std::string name;
  uint32_t attires = 1;  // (attires 1..n the game's pac has)
};
struct Caw {
  uint32_t slot = 0;
  std::string name;
  fs::path file;
};
struct PartRow {
  sl::Part part;
  std::string name, why;  // why: not usable (empty: usable)
  std::string note;       // (shown when usable: sl::PartNoteFor)
  bool on = true;
};

// A stock pac's attires (EMD <id><a>2 names in its table: the first 0x4000 bytes).
uint32_t AttiresOf(const fs::path& pac, uint32_t id) {
  std::ifstream in(pac, std::ios::binary);
  std::vector<char> head(0x4000);
  if (!in.read(head.data(), std::streamsize(head.size()))) return 0;
  uint32_t n = 0;
  for (uint32_t a = 0; a < 4; ++a) {
    char want[16];
    std::snprintf(want, sizeof want, "%06u%u2", id, a);
    if (std::search(head.begin(), head.end(), want, want + 8) != head.end()) n = a + 1;
  }
  return n;
}

std::vector<Star> ScanStars(uint8_t* base) {
  std::vector<Star> out;
  for (uint32_t id = 100; id <= 321; ++id) {
    char nm[24];
    std::snprintf(nm, sizeof nm, "ch%03u.pac", id);
    const fs::path pac = Game() / "pac" / "ch" / nm;
    std::error_code ec;
    if (!fs::exists(pac, ec)) continue;
    Star s;
    s.id = id;
    s.attires = AttiresOf(pac, id);
    if (!s.attires) continue;
    s.name = RosterName(base, id);
    if (s.name.empty()) s.name = "SUPERSTAR " + std::to_string(id);
    for (char& c : s.name) c = char(std::toupper(static_cast<unsigned char>(c)));
    out.push_back(std::move(s));
  }
  std::sort(out.begin(), out.end(), [](const Star& a, const Star& b) { return a.name < b.name; });
  return out;
}

std::vector<Caw> ScanCaws(uint8_t* base) {
  std::vector<Caw> out;
  const fs::path saves = svr2011::SuperstarModsSavesDir();
  for (uint32_t slot = 0; slot < 50 && !saves.empty(); ++slot) {
    char nm[32];
    std::snprintf(nm, sizeof nm, "%02uCreateSuperStar.cas", slot);
    std::error_code ec;
    if (!fs::exists(saves / nm, ec) || fs::file_size(saves / nm, ec) < kCasSize) continue;
    Caw c;
    c.slot = slot, c.file = saves / nm;
    c.name = RosterName(base, slot);
    if (c.name.empty()) c.name = "CREATED SUPERSTAR " + std::to_string(slot + 1);
    for (char& ch : c.name) ch = char(std::toupper(static_cast<unsigned char>(ch)));
    out.push_back(std::move(c));
  }
  return out;
}

// A CAW record's part and colours.
sl::Part PartOf(const uint8_t* r) {
  sl::Part p;
  p.record = Be16(r), p.category = r[2];
  for (int k = 0; k < 4; ++k) p.colours.push_back({r[24 + 4 * k + 1], r[24 + 4 * k + 2], r[24 + 4 * k + 3]});
  return p;
}

// The parts of a CAW attire (0 ORIGINAL, 1-3), each with whether it can go on a stock model.
std::vector<PartRow> ScanParts(const Caw& c, uint32_t attire) {
  std::vector<PartRow> out;
  std::ifstream in(c.file, std::ios::binary);
  std::vector<uint8_t> d((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  if (d.size() < kCasSize) return out;
  const uint32_t block = kCasBlock + attire * kCasBlockSize;
  const fs::path pac = Game() / "pac";
  auto add = [&](const uint8_t* r) {
    if (Be16(r) == 0xFFFF) return;
    PartRow row;
    row.part = PartOf(r);
    const char* name = sl::CategoryName(row.part.category);
    if (!*name) return;  // (logos, layers the page doesn't know)
    row.name = name;
    if (!sl::PartUsable(pac, row.part.category, row.part.record, row.why)) row.on = false;
    else row.note = sl::PartNoteFor(pac, row.part.category, row.part.record);
    out.push_back(std::move(row));
  };
  // the hair: ORIGINAL's base record, an attire's own copy (base when it has none)
  const uint8_t* hair = d.data() + kCasBase + 7 * kCasRec;
  if (attire && block + (kCasHair + 1) * kCasRec <= d.size() && Be16(d.data() + block + kCasHair * kCasRec) != 0xFFFF)
    hair = d.data() + block + kCasHair * kCasRec;
  add(hair);
  for (uint32_t i = 0; i < kCasLayers && block + (i + 1) * kCasRec <= d.size(); ++i) add(d.data() + block + i * kCasRec);
  return out;
}

void Text(ImDrawList* dl, ImFont* font, float size, ImVec2 at, ImU32 colour, const char* text) {
  dl->AddText(font ? font : ImGui::GetFont(), size, at, colour, svr2011::NxText(text).c_str());
}
ImVec2 TextSize(ImFont* font, float size, const char* text) {
  return (font ? font : ImGui::GetFont())->CalcTextSizeA(size, FLT_MAX, 0.0f, svr2011::NxText(text).c_str());
}
float Hint(ImDrawList* dl, float x, float cy, float s, const char* button, ImU32 colour, const char* label) {
  svr2011::NxHint(button, colour);
  const float r = 13 * s;
  dl->AddCircleFilled(ImVec2(x + r, cy), r, colour, 24);
  const ImVec2 gz = TextSize(g_menu_font, 16 * s, button);
  Text(dl, g_menu_font, 16 * s, ImVec2(x + r - gz.x * 0.5f, cy - gz.y * 0.5f), IM_COL32(255, 255, 255, 255), button);
  const ImVec2 lz = TextSize(g_menu_font, 18 * s, label);
  Text(dl, g_menu_font, 18 * s, ImVec2(x + r * 2 + 8 * s, cy - lz.y * 0.5f), IM_COL32(230, 230, 235, 255), label);
  return x + r * 2 + 8 * s + lz.x + 26 * s;
}

const char* const kNudgeName[4] = {"LEFT / RIGHT", "UP / DOWN", "FORWARD / BACK", "SIZE"};
constexpr float kNudgeStep[4] = {0.05f, 0.05f, 0.05f, 0.02f};

class StockLooksPage final : public rex::ui::ImGuiDialog {
 public:
  explicit StockLooksPage(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override;

 private:
  uint16_t PadButtons();
  void LoadStar();  // the chosen superstar / attire's saved look (nudge, the parts it has)
  void LoadParts();
  void Save();
  void Remove();

  std::vector<Star> stars_;
  std::vector<Caw> caws_;
  std::vector<PartRow> parts_;
  int col_ = 0, star_ = 0, star_top_ = 0, caw_ = 0, caw_top_ = 0, row_ = 0, row_top_ = 0;
  uint32_t attire_ = 1, caw_attire_ = 0;
  float nudge_[4] = {0, 0, 0, 1};
  std::string saved_, status_;  // saved_: the line looks.txt has for this superstar / attire
  uint16_t prev_buttons_ = 0;
  bool wait_release_ = false;
  Clock::time_point repeat_at_{}, opened_at_{};
};

uint16_t StockLooksPage::PadButtons() {
  using namespace rex::input;
  X_INPUT_STATE s = {};
  if (!g_input || !g_input->HeldState(0, &s)) return 0;
  uint16_t b = s.gamepad.buttons;
  constexpr int kDead = 16000;
  if (s.gamepad.thumb_ly > kDead) b |= X_INPUT_GAMEPAD_DPAD_UP;
  if (s.gamepad.thumb_ly < -kDead) b |= X_INPUT_GAMEPAD_DPAD_DOWN;
  if (s.gamepad.thumb_lx > kDead) b |= X_INPUT_GAMEPAD_DPAD_RIGHT;
  if (s.gamepad.thumb_lx < -kDead) b |= X_INPUT_GAMEPAD_DPAD_LEFT;
  return b;
}

void StockLooksPage::LoadStar() {
  saved_.clear();
  std::fill(nudge_, nudge_ + 3, 0.0f), nudge_[3] = 1;
  if (stars_.empty()) return;
  for (const auto& l : sl::ReadLooks(LooksFile()))
    if (l.superstar == stars_[size_t(star_)].id && l.attire == attire_) {
      saved_ = l.line;
      std::copy(l.nudge, l.nudge + 4, nudge_);
    }
}

void StockLooksPage::LoadParts() {
  parts_.clear();
  row_ = row_top_ = 0;
  if (caws_.empty()) return;
  parts_ = ScanParts(caws_[size_t(caw_)], caw_attire_);
}

void StockLooksPage::Save() {
  if (stars_.empty()) return;
  sl::Look l;
  l.superstar = stars_[size_t(star_)].id, l.attire = attire_;
  for (const auto& p : parts_)
    if (p.on && p.why.empty()) l.parts.push_back(p.part);
  std::copy(nudge_, nudge_ + 4, l.nudge);
  if (l.parts.empty()) {
    status_ = "NO PARTS CHOSEN - NOTHING SAVED";
    return;
  }
  const std::string line = sl::FormatLook(l);
  if (sl::SaveLook(LooksFile(), l.superstar, l.attire, line)) {
    saved_ = line;
    status_ = "SAVED - THE LOOK SHOWS FROM THE GAME'S NEXT START";
    REXLOG_INFO("[svr2011] stock looks page: saved {}", line);
  } else {
    status_ = "COULD NOT WRITE MODS\\STOCKLOOKS\\LOOKS.TXT";
  }
}

void StockLooksPage::Remove() {
  if (stars_.empty() || saved_.empty()) return;
  if (sl::SaveLook(LooksFile(), stars_[size_t(star_)].id, attire_, "")) {
    REXLOG_INFO("[svr2011] stock looks page: removed superstar {} attire {}", stars_[size_t(star_)].id, attire_);
    saved_.clear();
    status_ = "REMOVED - THE GAME'S OWN LOOK FROM THE NEXT START";
  }
}

void StockLooksPage::OnDraw(ImGuiIO& io) {
  using namespace rex::input;
  constexpr int kVisible = 9;
  if (g_open_requested.exchange(false)) {
    stars_ = ScanStars(g_base.load());
    caws_ = ScanCaws(g_base.load());
    col_ = star_ = star_top_ = caw_ = caw_top_ = 0;
    attire_ = 1, caw_attire_ = 0;
    status_.clear();
    LoadStar();
    LoadParts();
    wait_release_ = true;
    opened_at_ = Clock::now();
    g_open = true;
    REXLOG_INFO("[svr2011] stock looks page: open ({} superstars, {} Created Superstars)", stars_.size(), caws_.size());
  }
  if (!g_open) {
    if (g_wait_release && (!g_input || PadButtons() == 0)) g_wait_release = false;
    return;
  }
  // Input: controller edges with auto-repeat on the directions, keys, touch.
  const uint16_t buttons = PadButtons();
  if (wait_release_) {
    if (buttons == 0 && Clock::now() - opened_at_ > std::chrono::milliseconds(150)) wait_release_ = false;
    prev_buttons_ = buttons;
  }
  const uint16_t pressed = wait_release_ ? 0 : uint16_t(buttons & ~prev_buttons_);
  constexpr uint16_t kRepeat =
      X_INPUT_GAMEPAD_DPAD_UP | X_INPUT_GAMEPAD_DPAD_DOWN | X_INPUT_GAMEPAD_DPAD_LEFT | X_INPUT_GAMEPAD_DPAD_RIGHT;
  uint16_t act = pressed;
  const auto now = Clock::now();
  if (pressed & kRepeat) repeat_at_ = now + std::chrono::milliseconds(400);
  else if (!wait_release_ && (buttons & kRepeat) && now >= repeat_at_)
    act |= buttons & kRepeat, repeat_at_ = now + std::chrono::milliseconds(110);
  if (!wait_release_) prev_buttons_ = buttons;
  auto key = [](ImGuiKey k, bool rep = false) { return ImGui::IsKeyPressed(k, rep); };
  bool up = (act & X_INPUT_GAMEPAD_DPAD_UP) || key(ImGuiKey_UpArrow, true);
  bool down = (act & X_INPUT_GAMEPAD_DPAD_DOWN) || key(ImGuiKey_DownArrow, true);
  bool left = (act & X_INPUT_GAMEPAD_DPAD_LEFT) || key(ImGuiKey_LeftArrow, true);
  bool right = (act & X_INPUT_GAMEPAD_DPAD_RIGHT) || key(ImGuiKey_RightArrow, true);
  bool a = (pressed & X_INPUT_GAMEPAD_A) || key(ImGuiKey_Enter) || key(ImGuiKey_KeypadEnter) || key(ImGuiKey_Space);
  bool lb = (pressed & X_INPUT_GAMEPAD_LEFT_SHOULDER) || key(ImGuiKey_PageUp);
  bool rb = (pressed & X_INPUT_GAMEPAD_RIGHT_SHOULDER) || key(ImGuiKey_PageDown);
  bool save = (pressed & X_INPUT_GAMEPAD_X) || key(ImGuiKey_S);
  bool remove = (pressed & X_INPUT_GAMEPAD_Y) || key(ImGuiKey_Delete);
  bool back = (pressed & (X_INPUT_GAMEPAD_B | X_INPUT_GAMEPAD_BACK)) || key(ImGuiKey_Escape);

  // Layout in the game's 1280 x 720 frame, letterboxed.
  float fw = io.DisplaySize.x, fh = fw * 9.0f / 16.0f;
  if (fh > io.DisplaySize.y) fh = io.DisplaySize.y, fw = fh * 16.0f / 9.0f;
  const float ox = (io.DisplaySize.x - fw) * 0.5f, oy = (io.DisplaySize.y - fh) * 0.5f, s = fh / 720.0f;
  auto P = [&](float x, float y) { return ImVec2(ox + x * s, oy + y * s); };
  auto inside = [&](ImVec2 p0, ImVec2 p1) {
    const ImVec2 m = io.MousePos;
    return m.x >= p0.x && m.x < p1.x && m.y >= p0.y && m.y < p1.y;
  };
  const bool tap = !wait_release_ && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
  const float row_h = 44, gap = 4, list_top = 150;
  const float col_x[3] = {80, 440, 800}, col_w = 340;
  const int n_star = int(stars_.size()), n_caw = int(caws_.size()), n_rows = int(parts_.size()) + 4;
  if (tap)  // (a tapped row is chosen; in PARTS it is also switched on / off)
    for (int c = 0; c < 3; ++c)
      for (int r = 0; r < kVisible; ++r) {
        const float y = list_top + r * (row_h + gap);
        if (!inside(P(col_x[c], y), P(col_x[c] + col_w, y + row_h))) continue;
        const int top = c == 0 ? star_top_ : c == 1 ? caw_top_ : row_top_;
        const int n = c == 0 ? n_star : c == 1 ? n_caw : n_rows;
        if (top + r >= n) continue;
        col_ = c;
        if (c == 0 && star_ != top + r) star_ = top + r, attire_ = 1, LoadStar();
        else if (c == 1 && caw_ != top + r) caw_ = top + r, caw_attire_ = 0, LoadParts();
        else if (c == 2) row_ = top + r, a = row_ < int(parts_.size());
      }
  // Moves: a column's list; in PARTS' nudge rows LEFT / RIGHT change the value, elsewhere they change the column.
  const bool on_nudge = col_ == 2 && row_ >= int(parts_.size());
  if (on_nudge && (left || right)) {
    const int k = row_ - int(parts_.size());
    nudge_[k] += (right ? 1 : -1) * kNudgeStep[k];
    nudge_[k] = k == 3 ? std::clamp(nudge_[k], 0.6f, 1.6f) : std::clamp(nudge_[k], -2.0f, 2.0f);
  } else if (left && col_ > 0) {
    --col_;
  } else if (right && col_ < 2) {
    ++col_;
  }
  if (col_ == 0 && n_star) {
    const int was = star_;
    if (up) star_ = (star_ + n_star - 1) % n_star;
    if (down) star_ = (star_ + 1) % n_star;
    if (star_ != was) attire_ = 1, LoadStar();
    if (lb || rb) {
      const uint32_t n = stars_[size_t(star_)].attires;
      attire_ = (attire_ + (rb ? 0 : n - 2)) % n + 1;
      LoadStar();
    }
    if (a) col_ = 1;
  } else if (col_ == 1 && n_caw) {
    const int was = caw_;
    if (up) caw_ = (caw_ + n_caw - 1) % n_caw;
    if (down) caw_ = (caw_ + 1) % n_caw;
    if (lb || rb) caw_attire_ = (caw_attire_ + (rb ? 1 : 3)) % 4;
    if (caw_ != was || lb || rb) LoadParts();
    if (a) col_ = 2;
  } else if (col_ == 2) {
    if (up) row_ = (row_ + n_rows - 1) % n_rows;
    if (down) row_ = (row_ + 1) % n_rows;
    if (a && row_ < int(parts_.size())) {
      PartRow& p = parts_[size_t(row_)];
      if (p.why.empty()) p.on = !p.on;
    }
  }
  if (save) Save();
  if (remove) Remove();
  auto keep_in_view = [&](int sel, int& top, int n) {
    if (sel < top) top = sel;
    if (sel >= top + kVisible) top = sel - kVisible + 1;
    top = std::clamp(top, 0, std::max(0, n - kVisible));
  };
  keep_in_view(star_, star_top_, n_star);
  keep_in_view(caw_, caw_top_, n_caw);
  keep_in_view(row_, row_top_, n_rows);

  const ImU32 kWhite = IM_COL32(255, 255, 255, 255), kGrey = IM_COL32(170, 170, 178, 255),
              kDim = IM_COL32(110, 110, 118, 255), kGreen = IM_COL32(90, 200, 90, 255),
              kGold = IM_COL32(255, 200, 60, 255);
  ImDrawList* dl = ImGui::GetForegroundDrawList();
  dl->AddRectFilled(ImVec2(0, 0), io.DisplaySize, IM_COL32(0, 0, 0, 110));
  dl->AddRectFilled(P(60, 40), P(1220, 684), IM_COL32(8, 8, 12, 235), 10 * s);
  dl->AddRect(P(60, 40), P(1220, 684), IM_COL32(235, 235, 240, 255), 10 * s, 0, 2.5f * s);
  dl->AddRectFilled(P(66, 46), P(1214, 80), IM_COL32(24, 24, 30, 255), 6 * s);
  dl->AddQuadFilled(P(164, 46), P(606, 46), P(588, 80), P(152, 80), IM_COL32(12, 12, 16, 255));
  dl->AddQuad(P(164, 46), P(606, 46), P(588, 80), P(152, 80), IM_COL32(235, 235, 240, 255), 2 * s);
  {
    const ImVec2 tz = TextSize(g_title_font, 34 * s, "CREATE");
    Text(dl, g_title_font, 34 * s, ImVec2(P(378, 0).x - tz.x * 0.5f, P(0, 63).y - tz.y * 0.5f), kWhite, "CREATE");
    const ImVec2 pz = TextSize(g_menu_font, 22 * s, "SUPERSTAR LOOKS");
    Text(dl, g_menu_font, 22 * s, ImVec2(P(634, 0).x, P(0, 63).y - pz.y * 0.5f), kWhite, "SUPERSTAR LOOKS");
  }
  // column heads (the chosen column in gold) and their LB / RB choice
  char head[3][64];
  std::snprintf(head[0], sizeof head[0], "SUPERSTAR - ATTIRE %u", attire_);
  std::snprintf(head[1], sizeof head[1], "FROM - %s", caw_attire_ ? ("ATTIRE " + std::to_string(caw_attire_)).c_str() : "ORIGINAL");
  std::snprintf(head[2], sizeof head[2], "PARTS");
  for (int c = 0; c < 3; ++c) {
    Text(dl, g_menu_font, 19 * s, P(col_x[c], 108), c == col_ ? kGold : kGrey, head[c]);
    dl->AddLine(P(col_x[c], 136), P(col_x[c] + col_w, 136), c == col_ ? kGold : IM_COL32(60, 60, 68, 255), 2 * s);
  }
  auto draw_row = [&](int c, int r, bool sel, ImU32 colour, const std::string& left_text, const std::string& right_text,
                      ImU32 right_colour) {
    const float y = list_top + r * (row_h + gap);
    const ImVec2 p0 = P(col_x[c], y), p1 = P(col_x[c] + col_w, y + row_h);
    if (sel && c == col_)
      dl->AddRectFilledMultiColor(p0, p1, IM_COL32(150, 18, 20, 255), IM_COL32(95, 8, 10, 255), IM_COL32(95, 8, 10, 255),
                                  IM_COL32(150, 18, 20, 255));
    else
      dl->AddRectFilled(p0, p1, sel ? IM_COL32(60, 40, 44, 240) : IM_COL32(34, 34, 40, 235), 3 * s);
    Text(dl, g_menu_font, 18 * s, P(col_x[c] + 12, y + 11), colour, left_text.c_str());
    if (!right_text.empty()) {
      const ImVec2 rz = TextSize(g_menu_font, 14 * s, right_text.c_str());
      Text(dl, g_menu_font, 14 * s, ImVec2(P(col_x[c] + col_w - 10, 0).x - rz.x, P(0, y + 15).y), right_colour,
           right_text.c_str());
    }
  };
  const auto looks = sl::ReadLooks(LooksFile());
  for (int r = 0; r < kVisible && star_top_ + r < n_star; ++r) {
    const Star& st = stars_[size_t(star_top_ + r)];
    const bool has = std::any_of(looks.begin(), looks.end(), [&](const sl::Look& l) { return l.superstar == st.id; });
    draw_row(0, r, star_top_ + r == star_, kWhite, st.name, has ? "LOOK" : "", kGold);
  }
  if (!n_caw) Text(dl, g_menu_font, 17 * s, P(col_x[1] + 8, list_top + 10), kDim, "NO CREATED SUPERSTARS SAVED");
  for (int r = 0; r < kVisible && caw_top_ + r < n_caw; ++r)
    draw_row(1, r, caw_top_ + r == caw_, kWhite, caws_[size_t(caw_top_ + r)].name, "", kGrey);
  for (int r = 0; r < kVisible && row_top_ + r < n_rows; ++r) {
    const int i = row_top_ + r;
    if (i < int(parts_.size())) {
      const PartRow& p = parts_[size_t(i)];
      draw_row(2, r, i == row_, p.why.empty() ? (p.on ? kWhite : kGrey) : kDim, (p.on ? "[X] " : "[  ] ") + p.name,
               p.why.empty() ? (p.on ? "ON" : "OFF") : "CAN'T", p.why.empty() ? (p.on ? kGreen : kDim) : kDim);
    } else {
      const int k = i - int(parts_.size());
      char v[24];
      if (k == 3) std::snprintf(v, sizeof v, "x%.2f", nudge_[k]);
      else std::snprintf(v, sizeof v, "%+.0f MM", nudge_[k] * 100);  // (1 unit = 10 cm)
      draw_row(2, r, i == row_, kGrey, std::string("< ") + kNudgeName[k] + " >", v, kGold);
    }
  }
  // the chosen part's reason, the saved look, the last action
  {
    std::string info;
    if (col_ == 2 && row_ < int(parts_.size()))
      info = parts_[size_t(row_)].why.empty() ? parts_[size_t(row_)].note : parts_[size_t(row_)].why;
    Text(dl, g_menu_font, 15 * s, P(80, 590), kGold, info.c_str());
    Text(dl, g_menu_font, 15 * s, P(80, 612), kDim,
         saved_.empty() ? "THIS ATTIRE HAS NO LOOK (THE GAME'S OWN)" : "THIS ATTIRE HAS A LOOK - X SAVES OVER IT, Y REMOVES IT");
    Text(dl, g_menu_font, 15 * s, P(640, 612), kGreen, status_.c_str());
  }
  // footer (tappable)
  {
    const float cy = P(0, 660).y;
    float x = P(84, 0).x;
    const float xb = x;
    x = Hint(dl, x, cy, s, "B", IM_COL32(200, 40, 40, 255), "BACK");
    const float xa = x;
    x = Hint(dl, x, cy, s, "A", IM_COL32(60, 160, 60, 255), col_ == 2 ? "ON / OFF" : "CHOOSE");
    const float xlr = x;
    x = Hint(dl, x, cy, s, "LB", IM_COL32(90, 90, 100, 255), col_ == 0 ? "ATTIRE" : col_ == 1 ? "CAW ATTIRE" : "-");
    const float xx = x;
    x = Hint(dl, x, cy, s, "X", IM_COL32(40, 110, 210, 255), "SAVE LOOK");
    const float xy = x;
    x = Hint(dl, x, cy, s, "Y", IM_COL32(215, 170, 20, 255), "REMOVE LOOK");
    if (tap && io.MousePos.y > cy - 16 * s && io.MousePos.y < cy + 16 * s) {
      if (io.MousePos.x >= xb && io.MousePos.x < xa) back = true;
      else if (io.MousePos.x >= xx && io.MousePos.x < xy) Save();
      else if (io.MousePos.x >= xy && io.MousePos.x < x) Remove();
      else if (io.MousePos.x >= xlr && io.MousePos.x < xx && col_ == 0 && n_star) {
        attire_ = attire_ % stars_[size_t(star_)].attires + 1;
        LoadStar();
      }
    }
  }
  if (back) {
    if (col_ > 0 && !(tap)) {
      --col_;
    } else {
      REXLOG_INFO("[svr2011] stock looks page: closed");
      g_wait_release = true;
      g_open = false;
    }
  }
}

}  // namespace

namespace svr2011 {

void InstallStockLooksPage(rex::ui::ImGuiDrawer* drawer, rex::input::InputSystem* input, rex::memory::Memory* memory) {
  g_input = input;
  if (memory && !g_label) {
    struct L {
      uint32_t language;
      const char* text;
    };
    static const L kLabels[] = {{1, "SUPERSTAR LOOKS"},
                                {4, "LOOKS DES SUPERSTARS"},
                                {3, "SUPERSTAR-LOOKS"},
                                {5, "ASPECTO DE SUPERSTARS"},
                                {6, "LOOK DELLE SUPERSTAR"}};
    const uint32_t language = rex::cvar::Query<uint32_t>("user_language");
    const char* text = kLabels[0].text;
    for (const L& l : kLabels)
      if (l.language == language) text = l.text;
    const uint32_t n = uint32_t(std::strlen(text) + 1);
    if ((g_label = memory->SystemHeapAlloc(n))) std::memcpy(memory->TranslateVirtual<char*>(g_label), text, n);
  }
  new StockLooksPage(drawer);  // lives for the whole run
}

void SetStockLooksPageFonts(ImFont* menu, ImFont* title) {
  g_menu_font = menu;
  g_title_font = title;
}

void OpenStockLooksPage(uint8_t* base) {
  g_base = base;
  g_open_requested = true;
}

bool StockLooksPageHoldsInput() { return g_open.load() || g_wait_release.load(); }

uint32_t StockLooksString(uint32_t id) { return id == kStockLooksLabel ? g_label : 0; }

}  // namespace svr2011
