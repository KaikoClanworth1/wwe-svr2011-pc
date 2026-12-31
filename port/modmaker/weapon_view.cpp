
// The weapon in a superstar's hands (weapon_view.h). The motions are the player's own: pac\m.pac MOT/WEAP (what an
// Extreme Rules match loads, a bank a weapon type) and MOT/RUWM (the ladder's and the table's, with its rules'). The
// types a match lacks have the sets src/weapon_grip_bank.cpp makes, the game's own code, and else the steel chair's: in
// the order of the hook of sub_823941F8 (src/superstar_mods.cpp).
#include "weapon_view.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <vector>

#include "app.h"
#include "char_preview.h"
#include "json.h"
#include "svrfmt/motion_fbx.h"
#include "tool_run.h"
#include "weapon_gizmo.h"
#include "../src/weapon_grip_bank.h"

namespace mm {
namespace weapon_view {

using namespace svrfmt;

namespace {

constexpr int kChairType = 3, kHoldId = 15020, kLieId = 15000;
struct Action {
  int id;
  const char* name;
  const char* about;
};
// (what each is: K24_WEAPON_MODMAKER.md 4, from test matches and the tracks)
const Action kActions[] = {
    {kHoldId, "Holding it", "Standing with the weapon in the hand. The best place to put it right."},
    {15080, "Picking it up", "From the floor."},
    {15120, "Swing, a miss", "The standing attack that meets nobody."},
    {15121, "Swing, a hit", "The standing attack that connects."},
    {15110, "Running, a miss", "The attack on the run that meets nobody."},
    {15111, "Running, a hit", "The attack on the run that connects. How far apart the two stand here isn't measured."},
    {15150, "On the floor", "The strike at somebody who is down. (The opponent stands here.)"},
    {kLieId, "Lying there", "The weapon by itself on the floor. What you move in the hand moves here too."},
};

struct Bank {
  std::shared_ptr<const Bytes> data;
  std::map<uint32_t, bool> keys;  // id << 16 | x << 8 | y
  bool Has(int id, int x, int y) const { return keys.count(uint32_t(id) << 16 | uint32_t(x) << 8 | uint32_t(y)) != 0; }
};
struct Banks {
  std::vector<Bank> all;
  std::vector<Bank> grips;  // (one: the sets for the types a match lacks)
  std::string error;
  bool ready = false, loading = false;
  std::wstring game;
} g_banks;

void Collect(const Bytes& data, std::vector<Bank>& out, int deep = 0) {
  const Bytes raw = Unpack(data);
  if (raw.size() >= 0x114 && !std::memcmp(raw.data(), "YMKs", 4)) {
    Bank b;
    const uint32_t n = Le32(&raw[0x110]);
    for (uint32_t i = 0; i < n && 0x114 + 16 * (size_t(i) + 1) <= raw.size(); ++i) {
      const int id = Le16(&raw[0x114 + 16 * i + 2]);
      if (id >= 15000 && id < 16000) b.keys[Le32(&raw[0x114 + 16 * i])] = true;
    }
    if (b.keys.empty()) return;
    b.data = std::make_shared<const Bytes>(raw);
    out.push_back(std::move(b));
    return;
  }
  std::vector<PachEntry> kids;
  if (deep < 3 && PachRead(raw, kids))
    for (const auto& k : kids) Collect(k.data, out, deep + 1);
}

// The grip bank as the game makes it, its head and table turned round to a file's order.
void MakeGrips(const Bytes& we00, std::vector<Bank>& out) {
  std::vector<PachEntry> kids;
  if (!PachRead(Unpack(we00), kids)) return;
  std::map<int, Bytes> banks;
  for (const auto& k : kids)
    if (k.id == svr2011::kGripChair || k.id == svr2011::kGripExtinguisher || k.id == svr2011::kGripKendo || k.id == svr2011::kGripDumbbell || k.id == svr2011::kGripSmall)
      banks[int(k.id)] = Unpack(k.data);
  Bytes b;
  std::string why;
  if (!svr2011::BuildGripBank(banks, b, &why)) {
    Log("weapon view: no sets for the bat, dumbbell, fire extinguisher and tire (" + why + ")");
    return;
  }
  uint64_t h = 0xCBF29CE484222325ull;  // (the game takes only the bank it knows: weapon_grips.cpp kBankHash)
  for (uint8_t c : b) h = (h ^ c) * 0x100000001B3ull;
  if (h != 0x1BCACA8C81B123F4ull) {
    Log("weapon view: this m.pac's weapon motions aren't the game's own - the steel chair's stand in, as in the game");
    return;
  }
  const uint32_t n = Be32(&b[0x110]);
  auto turn = [&](size_t at) { std::reverse(b.begin() + std::ptrdiff_t(at), b.begin() + std::ptrdiff_t(at) + 4); };
  turn(0), turn(4), turn(0x110);
  for (size_t i = 0; i < size_t(n) * 4; ++i) turn(0x114 + i * 4);
  Collect(b, out);
}

void LoadBanks() {
  if (g_banks.game == g_game && (g_banks.ready || g_banks.loading)) return;
  if (g_banks.loading || Busy()) return;
  g_banks = {};
  g_banks.game = g_game, g_banks.loading = true;
  const std::wstring game = g_game;
  RunInBackground([game] {
    Progress("Reading the weapon motions ...");
    auto all = std::make_shared<std::vector<Bank>>(), grips = std::make_shared<std::vector<Bank>>();
    if (Bytes entry; ReadPacEntry(fs::path(game) / L"pac" / L"m.pac", "WE00", entry, "MOT ")) MakeGrips(entry, *grips);
    std::string error;
    for (const char* name : {"WEAP", "RUWM"}) {
      Bytes entry;
      if (ReadPacEntry(fs::path(game) / L"pac" / L"m.pac", name, entry, "MOT ")) Collect(entry, *all);
    }
    if (all->empty()) error = "The weapon motions can't be read from the game's pac\\m.pac.";
    OnUiThread([all, grips, error, game] {
      g_banks.loading = false;
      if (game != g_banks.game) return;
      g_banks.all = std::move(*all), g_banks.grips = std::move(*grips), g_banks.error = error, g_banks.ready = true;
    });
  });
}

const Bank* Find(int id, int x, int y) {
  for (const Bank& b : g_banks.all)
    if (b.Has(id, x, y)) return &b;
  return nullptr;
}

// The track a match plays for (id, type, y).
char_preview::WeaponTrackAt Track(int id, int type, int y) {
  if (const Bank* b = Find(id, type, y)) return {b->data, type, y};
  if (Find(15080, type, 0)) return {};  // (it has a set of its own, without this one)
  const bool made = !g_banks.grips.empty() && g_banks.grips[0].Has(15080, type, 1);
  const Bank* chair = y <= 1 || type == svr2011::kGripTire ? Find(id, kChairType, y) : nullptr;
  if (made && g_banks.grips[0].Has(id, type, y) && (type != svr2011::kGripTire || chair)) return {g_banks.grips[0].data, type, y};
  if (chair) return {chair->data, kChairType, y};
  return {};
}

int g_who = 0, g_other = 0;  // superstars' ids
int g_action = 0;
int g_extra = 0;             // (a motion picked by its number, 0 none)
char_preview::WeaponTool g_tool = char_preview::WeaponTool::kLook;
std::vector<WeaponHold> g_undo;
WeaponHold g_shown;          // (the hold the view's fit was made from)
bool g_have_shown = false;
bool g_handles = true;       // (weapon_gizmo.cpp)
std::string g_playing, g_error;
bool g_stand_in = false;     // (the motion shown is the steel chair's)
std::shared_ptr<const Bytes> g_pack;
int g_last = -10;
int g_test_key = -1;
int g_seen = -1;             // (the camera set for: 0 him alone, 1 the two, 2 the floor)

// ---- animations from WWE 2K24 or an FBX of the player's (tools/k24_weapon_anims.py), played here in place of the game's. For looking only: what is
// made holds events of the player's own m.pac, and no game on main reads a weapon mod's own motions yet. Never in a mod.
struct Move { std::string key, weapon, name; int people = 1; float seconds = 0; std::vector<int> fits; };
struct Own { std::shared_ptr<const Bytes> bank; std::string key, name, game; int x = 0, like = -1; bool fbx = false; };
const char* kNewerKey = "newer2k";  // (the Newer 2K games page's folder)
std::vector<Move> g_moves;
std::map<int, Own> g_own;           // by the motion's id
std::wstring g_moves_from;          // the folder g_moves is from
std::string g_moves_game;           // the game, "WWE 2K25, experimental"
std::string g_import_error;
bool g_import = false, g_import_all = false;
char g_import_find[48] = "";
std::string g_import_weapon;
std::string g_test_import;

// The player's own, from an FBX: whose movement of which file, for the superstar and the opponent.
struct FbxPick {
  std::wstring file;
  std::vector<svrfmt::FbxPerson> people;
  int person = 0, take = 0;
  const svrfmt::FbxPerson* Who() const { return person < int(people.size()) ? &people[size_t(person)] : nullptr; }
};
FbxPick g_fbx[2];                   // the superstar's, the opponent's
bool g_import_fbx = false;          // which list shows
bool g_fbx_auto = true;             // the hit is worked out
float g_fbx_hit = 0.5f;             // else: seconds from the start

// The 2K24 folder picked last, "" none.
std::wstring LastGame() {
  std::error_code ec;
  for (const auto& [key, path] : g_settings.other_game)
    if (key == kNewerKey && fs::is_directory(path, ec)) return path;
  return {};
}

bool Takes(int id) { return id == 15080 || id == 15120 || id == 15121 || id == 15110 || id == 15111 || id == 15150; }
bool IsPair(int id) { return id == 15121 || id == 15111; }

bool RunAnims(std::vector<std::wstring> args, const std::wstring& src, std::function<void(const Json&)> done) {
  if (!src.empty()) args.insert(args.begin() + 1, {L"--src", src});
  g_import_error.clear();
  return RunToolJson(L"k24_weapon_anims.py", args, [done](int code, const std::string& text) {
    Json j;
    ParseJson(text, j);
    if (code || !j["ok"].Truthy()) {
      g_import_error = ToolCancelled() ? "Stopped." : j["error"].Str().empty() ? "It can't be read (see the log)." : j["error"].Str();
      return Log("weapon animations: " + g_import_error);
    }
    done(j);
  });
}

void ReadMoves(const std::wstring& src) {
  if (Busy()) return Status("Wait for the running job to finish, then try again.");
  if (!ConvertersReady()) return;
  g_moves.clear(), g_moves_from = src;
  RunAnims({L"list"}, src, [src](const Json& j) {
    if (src != g_moves_from) return;
    g_moves_game = j["game"].Str() + (j["experimental"].Truthy() ? ", experimental" : "");
    for (const auto& r : j["moves"].items) {
      Move m;
      m.key = r["key"].Str(), m.weapon = r["weapon"].Str(), m.name = r["name"].Str(), m.people = r["people"].Int(), m.seconds = float(r["seconds"].n);
      for (const auto& f : r["fits"].items) m.fits.push_back(f.Int());
      g_moves.push_back(std::move(m));
    }
    OtherGamePicked(src, kNewerKey);
    Log("weapon animations: " + std::to_string(g_moves.size()) + " moves");
  });
}

void Import(const Move& m, int id, int like) {
  if (Busy()) return Status("Wait for the running job to finish, then try again.");
  if (!ConvertersReady()) return;
  const std::wstring out = (fs::path(g_game) / L"Mods" / L".convert" / L"weapon_anims" / std::to_wstring(id)).wstring();
  RunAnims({L"convert", L"--move", Wide(m.key), L"--id", std::to_wstring(id), L"--like", std::to_wstring(like), L"--game", g_game, L"--out", out}, g_moves_from,
           [id, like, key = m.key, name = m.weapon + ": " + m.name](const Json& j) {
    Bytes b;
    if (!svrfmt::ReadFile(j["file"].Str(), b)) return void(g_import_error = "The animation can't be read back.");
    Own o;
    o.bank = std::make_shared<const Bytes>(std::move(b)), o.key = key, o.name = name, o.x = j["x"].Int(), o.like = like, o.game = g_moves_game;
    g_own[id] = std::move(o);
    g_playing.clear(), g_error.clear();
    Status(name + " plays in the view. The hit is at " + std::to_string(j["hit"].Int()) + "/60 s: " + j["how"].Str() + ".");
  });
}

bool PickFbx(int who, const std::wstring& file) {
  FbxPick p;
  p.file = file;
  std::string err;
  p.people = svrfmt::FbxPeople(Utf8(file), err);
  if (p.people.empty()) return g_import_error = err, false;
  g_import_error.clear();
  p.take = p.people[0].best;
  g_fbx[who] = std::move(p);
  if (who == 0 && g_fbx[0].people.size() > 1) g_fbx[1] = g_fbx[0], g_fbx[1].person = 1, g_fbx[1].take = g_fbx[0].people[1].best;  // (both in one file)
  return true;
}

void ImportFbx(int id, int like) {
  if (Busy()) return Status("Wait for the running job to finish, then try again.");
  if (!ConvertersReady()) return;
  const fs::path dir = fs::path(g_game) / L"Mods" / L".convert" / L"weapon_anims" / std::to_wstring(id);
  std::error_code ec;
  fs::create_directories(dir, ec);
  std::vector<std::wstring> args = {L"own", L"--id", std::to_wstring(id), L"--like", std::to_wstring(like), L"--game", g_game, L"--out", dir.wstring()};
  for (int k = 0; k < (IsPair(id) ? 2 : 1); ++k) {
    const std::wstring f = (dir / (k ? L"him.motion" : L"me.motion")).wstring();
    if (!svrfmt::WriteFbxMotion(Utf8(g_fbx[k].file), g_fbx[k].person, g_fbx[k].take, Utf8(f), g_import_error)) return;
    args.push_back(k ? L"--him" : L"--me"), args.push_back(f);
  }
  if (!g_fbx_auto) args.push_back(L"--hit"), args.push_back(std::to_wstring(g_fbx_hit));
  RunAnims(args, L"", [id, like, name = Utf8(fs::path(g_fbx[0].file).filename().wstring())](const Json& j) {
    Bytes b;
    if (!svrfmt::ReadFile(j["file"].Str(), b)) return void(g_import_error = "The animation can't be read back.");
    Own o;
    o.bank = std::make_shared<const Bytes>(std::move(b)), o.name = name, o.x = j["x"].Int(), o.like = like, o.fbx = true;
    g_own[id] = std::move(o);
    g_playing.clear(), g_error.clear();
    const float at = float(j["hit"].Int()) / 60;
    if (g_fbx_auto) g_fbx_hit = at;
    char say[160];
    std::snprintf(say, sizeof say, " plays in the view. The %s is at %.2f s: %s. ", id == 15080 ? "grab" : "hit", double(at), j["how"].Str().c_str());
    Status(name + say + j["note"].Str() + (j["rest"].Truthy() ? "" : " The file has no rest pose: if the arms look twisted, export the model with it."));
  });
}

std::wstring ChPac(int id) { return (fs::path(g_game) / L"pac" / L"ch" / (L"ch" + std::to_wstring(id) + L".pac")).wstring(); }

constexpr float kDeg = 57.29578f;
char_preview::WeaponFit FitOf(const WeaponHold& h) {
  char_preview::WeaponFit f;
  const float cx = std::cos(h.turn[0] / kDeg), sx = std::sin(h.turn[0] / kDeg), cy = std::cos(h.turn[1] / kDeg), sy = std::sin(h.turn[1] / kDeg),
              cz = std::cos(h.turn[2] / kDeg), sz = std::sin(h.turn[2] / kDeg);
  const float r[9] = {cz * cy, cz * sy * sx - sz * cx, cz * sy * cx + sz * sx, sz * cy, sz * sy * sx + cz * cx, sz * sy * cx - cz * sx, -sy, cy * sx, cy * cx};
  std::copy(r, r + 9, f.r);
  for (int k = 0; k < 3; ++k) f.t[k] = h.move[k] / 10;
  return f;
}
WeaponHold HoldOf(const char_preview::WeaponFit& f) {
  WeaponHold h;
  const float* r = f.r;
  const float s = std::clamp(-r[6], -1.0f, 1.0f);
  h.turn[1] = std::asin(s) * kDeg;
  if (std::fabs(s) > 0.99999f) h.turn[0] = 0, h.turn[2] = std::atan2(-r[1], r[4]) * kDeg;
  else h.turn[0] = std::atan2(r[7], r[8]) * kDeg, h.turn[2] = std::atan2(r[3], r[0]) * kDeg;
  for (int k = 0; k < 3; ++k) h.move[k] = f.t[k] * 10;
  return h;
}
bool Same(const WeaponHold& a, const WeaponHold& b) { return !std::memcmp(&a, &b, sizeof a); }

bool StarCombo(const char* label, int& id) {
  const StarInfo* now = StarById(id);
  bool changed = false;
  if (ImGui::BeginCombo(label, now ? now->name.c_str() : "(pick one)")) {
    for (const auto& s : Stars()) {
      ImGui::PushID(s.id);
      if (ImGui::Selectable(s.name.c_str(), s.id == id)) id = s.id, changed = true;
      ImGui::PopID();
    }
    ImGui::EndCombo();
  }
  return changed;
}

// Starts motion `id` for a weapon of type `type` as a match plays it.
void Start(int id, int type) {
  g_error.clear(), g_playing.clear(), g_stand_in = false;
  const bool lies = id == kLieId;
  const auto own = g_own.find(id);
  if (own != g_own.end()) {
    const auto at = [&](int y) { return char_preview::WeaponTrackAt{own->second.bank, own->second.x, y}; };
    std::string why;
    if (!char_preview::SetWeaponMotion(id, at(0), IsPair(id) ? at(1) : char_preview::WeaponTrackAt{}, at(IsPair(id) ? 2 : 1), false, id == 15080, &why)) {
      g_error = "Can't be shown: " + why + ".";
      return;
    }
  }
  char_preview::WeaponTrackAt weapon = lies ? Track(id, type, 0) : Track(id, type, 2), him, me;
  const bool pair = !lies && weapon.bank;
  if (pair) him = Track(id, type, 1);
  else if (!lies) weapon = Track(id, type, 1);
  if (!weapon.bank && own == g_own.end()) {
    g_error = "No motion for it in a match.";
    return;
  }
  if (!lies) {
    me = Track(id, type, 0);
    if (const Bank* b = me.bank && id != kHoldId ? nullptr : Find(id, 0, 0)) me = {b->data, 0, 0};  // (the hold's body is one for all weapons)
  }
  g_stand_in = weapon.x != type && own == g_own.end();
  std::string why;
  const bool alone = lies || id == kHoldId || id == 15080;
  if (own == g_own.end() && !char_preview::SetWeaponMotion(id, me, him, weapon, lies, alone, &why)) {
    g_error = "Can't be shown: " + why + ".";
    return;
  }
  if (const int see = lies ? 2 : int(!alone); g_seen != see) {  // (him from the front, the two from the side; the rings where something is hit)
    g_seen = see;
    char_preview::SetCamera(alone ? 0.45f : 1.35f, lies ? 0.35f : 0.15f, lies ? 1.15f : alone ? 0.7f : 0.6f);
    char_preview::SetHits(!alone);
  }
  g_playing = std::to_string(id) + "/" + std::to_string(type);
  char_preview::Play().playing = true;
  if (g_test_key >= 0) char_preview::Play().key = float(g_test_key), char_preview::Play().playing = false;
}

// Under the motions' buttons: whose animation plays, and the list to pick another from.
void ImportBar(int id, int like) {
  if (!g_test_import.empty() && !Busy()) {  // (test: the list, then the move)
    static int step = 0;
    const auto src = LastGame();
    if (const size_t dot = g_test_import.find(".fbx"); dot != std::string::npos) {  // (test: <file.fbx>[*<the opponent's file.fbx>])
      const size_t star = g_test_import.find('*');
      g_import = g_import_fbx = true;
      if (PickFbx(0, Wide(g_test_import.substr(0, star))) && (star == std::string::npos || PickFbx(1, Wide(g_test_import.substr(star + 1))))) ImportFbx(id, like);
      if (!g_import_error.empty()) Log("weapon animations: " + g_import_error);
      g_test_import.clear();
    } else if (step == 0 && !src.empty()) step = 1, g_import = true, ReadMoves(src);
    else if (step == 1 && !g_moves.empty()) {
      step = 2;
      for (const auto& m : g_moves)
        if (m.key == g_test_import) Import(m, id, like);
    } else if (step == 2) g_test_import.clear();
  }
  for (auto it = g_own.begin(); it != g_own.end();) it = it->second.like != like ? g_own.erase(it) : std::next(it);  // (made for another weapon's motions)
  if (!Takes(id)) return;
  const auto own = g_own.find(id);
  if (own != g_own.end()) {
    ImGui::TextUnformatted(("Playing " + own->second.name + (own->second.game.empty() ? "" : " (" + own->second.game + ")")).c_str());
    ImGui::SameLine();
    if (ImGui::SmallButton("Back to the game's")) {
      g_own.erase(own), g_playing.clear();
      return;
    }
    ImGui::SameLine();
  }
  if (ImGui::SmallButton(g_import ? "Close the list" : own != g_own.end() ? "Try another" : "Try another animation")) {
    g_import = !g_import;
    const auto src = LastGame();
    if (g_import && !g_import_fbx && g_moves.empty() && !src.empty() && !Busy()) ReadMoves(src);
  }
  ImGui::SameLine();
  ImGui::TextDisabled("(?)");
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("To look at only: it isn't saved with the weapon yet.");
}

// "My own": the files, who is who, and when it hits.
void FbxPanel(int id, int like) {
  static const COMDLG_FILTERSPEC kFbx[] = {{L"An animation (FBX)", L"*.fbx"}};
  const bool pair = IsPair(id);
  for (int k = 0; k < (pair ? 2 : 1); ++k) {
    ImGui::PushID(k);
    FbxPick& p = g_fbx[k];
    ImGui::SeparatorText(k ? "The opponent" : "The superstar");
    if (ImGui::Button(p.file.empty() ? "Pick an FBX ..." : "Another file ...", ImVec2(-1, 0))) {
      const std::wstring f = PickFile(false, k ? L"The opponent's animation" : L"The superstar's animation", kFbx, 1);
      if (!f.empty()) PickFbx(k, f);
    }
    if (const auto* who = p.Who()) {
      const std::string file = Utf8(fs::path(p.file).filename().wstring());
      ImGui::TextWrapped("%s", file.c_str());
      if (p.people.size() > 1) {
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##who", who->name.c_str())) {
          for (size_t i = 0; i < p.people.size(); ++i) {
            ImGui::PushID(int(i));
            if (ImGui::Selectable(p.people[i].name.c_str(), p.person == int(i))) p.person = int(i), p.take = p.people[i].best;
            ImGui::PopID();
          }
          ImGui::EndCombo();
        }
        who = p.Who();
      }
      if (who->takes.size() > 1) {
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##take", who->takes[size_t(p.take)].name.c_str())) {
          for (size_t i = 0; i < who->takes.size(); ++i) {
            ImGui::PushID(int(i));
            char row[200];
            std::snprintf(row, sizeof row, "%s   %.1f s", who->takes[i].name.c_str(), who->takes[i].seconds);
            if (ImGui::Selectable(row, p.take == int(i))) p.take = int(i);
            ImGui::PopID();
          }
          ImGui::EndCombo();
        }
      }
      ImGui::TextDisabled("%.1f s, %s", who->takes[size_t(p.take)].seconds, who->rig.c_str());
    }
    ImGui::PopID();
  }
  ImGui::Separator();
  ImGui::Checkbox(id == 15080 ? "Find the grab by itself" : "Find the hit by itself", &g_fbx_auto);
  const bool ready = g_fbx[0].Who() && (!pair || g_fbx[1].Who());
  bool go = false;
  if (!g_fbx_auto) {
    const auto* who = g_fbx[0].Who();
    ImGui::SetNextItemWidth(-1);
    ImGui::SliderFloat("##fbx_hit", &g_fbx_hit, 0, who ? float(std::min(15.0, who->takes[size_t(g_fbx[0].take)].seconds)) : 3.0f, id == 15080 ? "grabs at %.2f s" : "hits at %.2f s", ImGuiSliderFlags_AlwaysClamp);
    const auto own = g_own.find(id);
    go = ImGui::IsItemDeactivatedAfterEdit() && own != g_own.end() && own->second.fbx;  // (it plays already: made again)
  }
  ImGui::BeginDisabled(!ready || Busy());
  PushAccent();
  go |= ImGui::Button("Play it", ImVec2(-1, 0));
  PopAccent();
  ImGui::EndDisabled();
  if (go && ready) ImportFbx(id, like);
  ImGui::PushTextWrapPos(0);
  ImGui::TextDisabled("%s", pair && !g_fbx[1].Who() ? "A hit needs two people: both in one FBX, or a file each."
                                                    : "From Blender, Mixamo, Maya ... with a human skeleton. Export the model with it, so its T or A pose is in the file.");
  ImGui::PopTextWrapPos();
}

// The list itself, beside the view.
void ImportList(int id, int like, float w, float h) {
  ImGui::BeginChild("weapon_anims", ImVec2(w, h), ImGuiChildFlags_Borders);
  ImGui::PushTextWrapPos(0);
  ImGui::TextDisabled("To look at only: it isn't saved with the weapon yet.");
  ImGui::PopTextWrapPos();
  if (ImGui::RadioButton("WWE 2K games", !g_import_fbx)) g_import_fbx = false, g_import_error.clear();
  ImGui::SameLine();
  if (ImGui::RadioButton("My own (FBX)", g_import_fbx)) g_import_fbx = true, g_import_error.clear();
  if (!g_import_error.empty()) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 0.75f, 0.35f, 1));
    ImGui::TextWrapped("%s", g_import_error.c_str());
    ImGui::PopStyleColor();
  }
  if (g_import_fbx) {
    FbxPanel(id, like);
    ImGui::EndChild();
    return;
  }
  if (ImGui::SmallButton(g_moves.empty() ? "Pick the game's folder ..." : "Another folder ...")) {
    const std::wstring dir = PickFolder(L"The game's folder (the one with the .cak files): WWE 2K24, or another 2K game to try");
    if (!dir.empty()) ReadMoves(dir);
  }
  if (g_moves.empty()) {
    ImGui::TextWrapped("%s", Busy() ? "Reading the game's animations ..." : "They are read from your own copy of WWE 2K24. WWE 2K20, 2K22, 2K23 and 2K25 are experimental.");
    ImGui::EndChild();
    return;
  }
  ImGui::SetNextItemWidth(-1);
  if (ImGui::BeginCombo("##anim_weapon", g_import_weapon.empty() ? "Every weapon" : g_import_weapon.c_str())) {
    if (ImGui::Selectable("Every weapon", g_import_weapon.empty())) g_import_weapon.clear();
    std::string last;
    for (const auto& m : g_moves)
      if (m.weapon != last && ImGui::Selectable((last = m.weapon).c_str(), g_import_weapon == m.weapon)) g_import_weapon = m.weapon;
    ImGui::EndCombo();
  }
  ImGui::SetNextItemWidth(-1);
  ImGui::InputTextWithHint("##anim_find", "Find", g_import_find, sizeof g_import_find);
  ImGui::Checkbox("Every other move too", &g_import_all);
  ImGui::Separator();
  ImGui::BeginChild("weapon_anim_rows");
  const std::string find = Lower(g_import_find);
  int shown = 0;
  ImGui::BeginDisabled(Busy());
  for (const auto& m : g_moves) {
    const bool fits = std::find(m.fits.begin(), m.fits.end(), id) != m.fits.end();
    if ((!fits && !g_import_all) || (IsPair(id) && m.people < 2) || (!g_import_weapon.empty() && m.weapon != g_import_weapon)) continue;
    const std::string text = m.weapon + ": " + m.name;
    if (!find.empty() && Lower(text).find(find) == std::string::npos) continue;
    ++shown;
    char row[256];
    std::snprintf(row, sizeof row, "%s   %.1f s##%s", text.c_str(), double(m.seconds), m.key.c_str());
    const auto now = g_own.find(id);
    if (ImGui::Selectable(row, now != g_own.end() && now->second.key == m.key)) Import(m, id, like);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", text.c_str());
  }
  ImGui::EndDisabled();
  if (!shown) ImGui::TextWrapped("Nothing here. Pick every weapon, or tick the box.");
  ImGui::EndChild();
  ImGui::EndChild();
}

void Controls() {
  char_preview::Playback& p = char_preview::Play();
  if (ImGui::Button(p.playing ? "Pause" : "Play", ImVec2(70 * g_scale, 0))) p.playing = !p.playing;
  ImGui::SameLine();
  if (ImGui::Button("<", ImVec2(30 * g_scale, 0))) p.key = std::max(0.0f, std::floor(p.key) - 1), p.playing = false;
  ImGui::SameLine();
  if (ImGui::Button(">", ImVec2(30 * g_scale, 0))) p.key = std::min(float(std::max(0, p.keys - 1)), std::floor(p.key) + 1), p.playing = false;
  ImGui::SameLine();
  ImGui::SetNextItemWidth(std::max(80.0f, ImGui::GetContentRegionAvail().x - 120 * g_scale));
  float key = p.key;
  if (ImGui::SliderFloat("##weapon_key", &key, 0, float(std::max(0, p.keys - 1)), "%.0f")) p.key = key, p.playing = false;
  const char_preview::WeaponReach reach = char_preview::Reach();
  if (reach.from >= 0 && p.keys > 1) {  // (the hit window, marked on the slider)
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    const float w = b.x - a.x, k = 1.0f / float(p.keys - 1);
    ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(a.x + w * float(reach.from) * k, b.y - 4 * g_scale), ImVec2(a.x + w * std::min(1.0f, float(reach.to + 1) * k), b.y), IM_COL32(255, 70, 70, 230));
  }
  ImGui::SameLine();
  ImGui::SetNextItemWidth(-1);
  ImGui::SliderFloat("##weapon_speed", &p.speed, 0.1f, 2.0f, "x%.1f");
}

}  // namespace

void Reset() {
  g_undo.clear();
  g_have_shown = false;
}

void TestStart(const std::string& spec) {
  int id = 0, key = -1, who = 0, other = 0;
  char move[400] = "";
  std::sscanf(spec.c_str(), "%d,%d,%d,%d,%399[^\r\n]", &id, &key, &who, &other, move);
  g_test_import = move;
  g_action = -1, g_extra = id, g_test_key = key;
  for (size_t i = 0; i < std::size(kActions); ++i)
    if (kActions[i].id == id) g_action = int(i), g_extra = 0;
  if (who) g_who = who;
  if (other) g_other = other;
}

bool Draw(std::shared_ptr<const Bytes> pack, const StockWeapon& like, WeaponHold& hold) {
  using char_preview::WeaponTool;
  LoadBanks();
  if (!g_banks.ready) {
    ImGui::TextDisabled("Reading the weapon motions ...");
    return false;
  }
  if (!g_banks.error.empty()) {
    ImGui::TextWrapped("%s", g_banks.error.c_str());
    return false;
  }
  const auto& stars = Stars();
  if (stars.empty()) {
    ImGui::TextDisabled("The superstars can't be read from the game.");
    return false;
  }
  if (!StarById(g_who)) g_who = stars.front().id;
  if (!StarById(g_other)) g_other = stars[stars.size() > 1 ? 1 : 0].id;
  const int frame = ImGui::GetFrameCount();
  const bool back = frame > g_last + 1;  // (another page may have used the preview since)
  g_last = frame;
  char_preview::KeepWeapon();
  char_preview::SetHeight(1.0f);
  char_preview::SetModel(ChPac(g_who), g_game);
  char_preview::SetDummy(ChPac(g_other));
  if (back || pack != g_pack) char_preview::SetWeapon(pack, like.spheres), g_pack = pack;
  if (back) g_playing.clear(), g_have_shown = false;
  if (back) g_seen = -1;

  ImGui::SetNextItemWidth(190 * g_scale);
  StarCombo("Superstar", g_who);
  ImGui::SameLine();
  ImGui::SetNextItemWidth(190 * g_scale);
  StarCombo("Opponent", g_other);
  // what to play
  const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
  for (size_t i = 0; i < std::size(kActions); ++i) {
    const float need = ImGui::CalcTextSize(kActions[i].name).x + ImGui::GetStyle().FramePadding.x * 2;
    if (i && ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + need < right) ImGui::SameLine();
    const bool on = g_action == int(i);
    if (on) PushAccent();
    if (ImGui::Button(kActions[i].name)) g_action = int(i), g_extra = 0, g_playing.clear(), g_test_key = -1;
    if (on) PopAccent();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", kActions[i].about);
  }
  const int id = g_action >= 0 ? kActions[g_action].id : g_extra;
  if (g_playing != std::to_string(id) + "/" + std::to_string(like.grip) && g_error.empty()) Start(id, like.grip);
  ImportBar(id, like.id);
  static int error_for = 0, error_type = 0;  // (another motion or weapon: tried again)
  if (id != error_for || like.grip != error_type) {
    error_for = id, error_type = like.grip;
    if (!g_error.empty()) Start(id, like.grip);
  }
  // the mouse
  const struct {
    WeaponTool tool;
    const char *name, *about;
  } kTools[] = {{WeaponTool::kLook, "Look round", "Drag: look round. The wheel: closer. Pull an arrow to move the weapon, a ring to turn it. Shift: slowly, Ctrl: in steps."},
                {WeaponTool::kGrip, "Hold it here", "Click the spot of the weapon that belongs in the hand."},
                {WeaponTool::kMove, "Move it", "Drag the weapon in the hand. Shift: slowly."},
                {WeaponTool::kTurn, "Turn it", "Drag to turn the weapon about the hand. Ctrl: like the hands of a clock. Shift: slowly."}};
  const char* about = "";
  for (const auto& t : kTools) {
    if (&t != kTools) ImGui::SameLine();
    if (ImGui::RadioButton(t.name, g_tool == t.tool)) g_tool = t.tool;
    if (g_tool == t.tool) about = t.about;
  }
  char_preview::SetWeaponTool(g_tool);
  if (g_tool != WeaponTool::kLook && char_preview::Play().playing) char_preview::Play().playing = false;  // (it stands still to be worked on)
  bool changed = false;
  auto set = [&](const WeaponHold& h, bool keep) {
    if (keep && !Same(h, hold)) g_undo.push_back(hold);
    hold = h, changed = true;
  };
  ImGui::SameLine();
  ImGui::BeginDisabled(g_undo.empty());
  if (ImGui::SmallButton("Undo") && !g_undo.empty()) {
    const WeaponHold h = g_undo.back();
    g_undo.pop_back();
    set(h, false);
  }
  ImGui::EndDisabled();
  ImGui::SameLine();
  ImGui::BeginDisabled(!hold.Any());
  if (ImGui::SmallButton("Put it back")) set(WeaponHold(), true);
  ImGui::EndDisabled();
  ImGui::PushTextWrapPos(0);  // (the line ran past the page's right edge - Main, 29 Dec)
  ImGui::TextDisabled("%s  Middle drag: slide the view.", about);
  ImGui::TextDisabled("One turn and place for everything: in the hand, picked up, lying and in flight.");
  ImGui::PopTextWrapPos();

  if (!g_have_shown || !Same(g_shown, hold)) char_preview::SetWeaponFit(FitOf(hold)), g_shown = hold, g_have_shown = true;
  if (!g_error.empty()) ImGui::TextColored(ImVec4(1, 0.75f, 0.35f, 1), "%s", g_error.c_str());
  const float line = ImGui::GetTextLineHeightWithSpacing(), below = ImGui::GetFrameHeightWithSpacing() + line * (g_stand_in ? 3.2f : 2.1f);
  const ImVec2 room = ImGui::GetContentRegionAvail();
  const float high = std::max(120.0f, room.y - below);
  if (g_import && Takes(id)) {
    ImportList(id, like.id, room.x * 0.42f, high);
    ImGui::SameLine();
  }
  char_preview::Draw(ImGui::GetContentRegionAvail().x, high);
  const bool pulled = weapon_gizmo::Draw(g_handles && g_tool != WeaponTool::kGrip);
  if (char_preview::WeaponEdited() || pulled) {
    const WeaponHold h = HoldOf(char_preview::GetWeaponFit());
    set(h, true);
    g_shown = h;
  }
  Controls();
  bool hits = char_preview::Hits();
  if (ImGui::Checkbox("What it hits", &hits)) char_preview::SetHits(hits);
  if (ImGui::IsItemHovered())
    ImGui::SetTooltip("Orange: where the weapon hits, red while it does. Green: where the opponent is hit.\nThese go with the weapon it acts like: moving the model doesn't move them.");
  ImGui::SameLine();
  ImGui::Checkbox("Handles", &g_handles);
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("The arrows and rings at the hand, to move and turn the weapon.\nThe rings turn it about the palm.");
  const char_preview::WeaponReach r = char_preview::Reach();
  ImGui::SameLine();
  if (id == 15121 || id == 15111) ImGui::TextDisabled("Plays once a swing has met the opponent.");
  else if (r.from < 0) ImGui::TextDisabled("Nothing is hit in this one.");
  else if (r.hit >= 0) ImGui::TextDisabled("Meets an opponent who stands %.1f to %.1f metres ahead.", double(r.closest) / 10, double(r.furthest) / 10);
  else ImGui::TextDisabled("Meets nobody who stands up.");
  if (g_stand_in) ImGui::TextWrapped("A match has no motions of its own for the %s: it plays the steel chair's, as here.", like.name.c_str());
  return changed;
}

}  // namespace weapon_view
}  // namespace mm
