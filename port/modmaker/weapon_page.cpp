// A weapon for Extreme Rules and backstage matches (the game: src/weapon_mods.cpp; format: docs/SVRMOD_FORMAT.md 3.10):
// one of the game's own weapons with new pictures, or a model from an FBX / OBJ file. It acts like a stock weapon (grip,
// swings, sounds, damage). Installs into <game>\Mods\Weapons\<id>.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>

#include <fstream>

#include "app.h"
#include "audio_out.h"
#include "../src/weapon_sound_file.h"
#include "blender_link.h"
#include "svrfmt/model_objects.h"
#include "editor.h"
#include "svrfmt/arena.h"
#include "svrfmt/png.h"
#include "../src/mod_folder.h"
#include "../src/weapon_grip_bank.h"
#include "svrfmt/weapon.h"
#include "weapon_view.h"

namespace mm {
namespace weapon_page {

using namespace svrfmt;

namespace {

enum Base { kStock, kFile, kOpened };  // what the model comes from
// The events a weapon can bring a sound of its own for (kSounds, below, has one entry each: hit, drop, break).
constexpr int kSoundEvents = 3;
struct Weapon {
  char name[48] = "", author[48] = "", version[16] = "1.0";
  int like = 4, stock = 4;  // acts like; (kStock) the model
  int base = kStock;
  std::wstring file;
  Bytes opened;             // (kOpened) an opened mod's weapon.pac
  bool opened_stock = false;
  bool fit = true;
  float size = 1, turn[3] = {}, move[3] = {};
  int obj_unit = 0;         // 0 metres, 1 centimetres
  int picture_max = 0;
  std::map<std::string, std::wstring> pictures;  // texture -> picture file
  int break_hits = -1, sounds = 0;
  float damage = -1;        // what a hit takes (-1: like='s)
  int weight = -1;          // 0 light .. 2 heavy (-1: like='s)
  bool own_hits = false;    // its own hit spheres (else like='s)
  std::vector<std::array<float, 4>> hits;  // x y z radius, on the model (5 at most)
  WeaponHold hold;          // how it lies in the hand (weapon_view.cpp)
  int pool = 0;             // 0 both, 1 Extreme Rules, 2 backstage
  std::string pose;         // manifest pose=: a turn and place of its own per state (PoseLine; "" none)
  std::wstring icon;        // its picture on the wheel under the ring: a picture file ("" none)
  Bytes icon_opened;        // (an opened mod's icon.png, kept as it is until another is picked)
  std::vector<std::wstring> sound[kSoundEvents];  // its own sounds (kSounds): up to four files each, taken in turn (none: the borrowed sound)
};
Weapon g_w;

// The weapon's own sounds (Main, 30 Dec; the game half is hctp-audio's, src/weapon_sounds.cpp, in main 7deb266c): files in
// the mod's own folder, named by three manifest keys, up to four an event, taken in turn - sound_hit=a.wav,b.wav. The
// rules are the game's own (src/weapon_sound_file.h: BadName, ReadWav, the limits), so page and game say the same: a
// .wav (PCM of 8 to 32 bits, or 32-bit float) or .mp3, 2 MB and 6 seconds a file at most, 24 seconds a mod; the game
// refuses a longer file, it does not cut it. No key at a swing: the game asks for no weapon sound there.
// Not on the page until the game has played one (kOwnSounds; SVR2011_TEST_WEAPON_SOUNDS=1 shows the rows); an opened
// mod's sounds are kept and written back either way.
constexpr bool kOwnSounds = true;
namespace ws = svr2011::weapon_sound;
struct SoundKind {
  const char* key;    // the manifest key; the files in the mod are <key>.wav, <key>_2.mp3 ...
  const char* label;
};
constexpr SoundKind kSounds[kSoundEvents] = {{"sound_hit", "When it hits"}, {"sound_drop", "When it lands"}, {"sound_break", "When it breaks"}};
bool OwnSoundsOn() {
  static const bool test = _wgetenv(L"SVR2011_TEST_WEAPON_SOUNDS") != nullptr;
  return kOwnSounds || test;
}
// What a picked file is: its length (a .wav at once, by the game's own reader; an .mp3 once the page's player has decoded
// it - one at a time, MeasureSounds) and why the game would not take it ("" = it would).
struct SoundFacts {
  double seconds = -1;  // -1 not known yet
  uint64_t bytes = 0;
  std::string bad;
};
std::map<std::wstring, SoundFacts> g_sound_facts;
std::wstring g_sound_measuring;  // (the .mp3 the player is decoding for its length)
SoundFacts& SoundOf(const std::wstring& f) {
  const auto it = g_sound_facts.find(f);
  if (it != g_sound_facts.end()) return it->second;
  SoundFacts& x = g_sound_facts[f];
  std::error_code ec;
  x.bytes = fs::file_size(f, ec);
  const std::string ext = Lower(Utf8(fs::path(f).extension().wstring()));
  if (ec) x.bad = "the file is gone", x.seconds = 0;
  else if (ext != ".wav" && ext != ".mp3") x.bad = "only .wav and .mp3 files are taken", x.seconds = 0;
  else if (x.bytes > ws::kMostBytes) x.bad = "it is bigger than 2 MB", x.seconds = 0;
  else if (ext == ".wav") {
    std::ifstream in(fs::path(f), std::ios::binary);
    std::vector<float> mono;
    int rate = 0;
    if (const char* why = ws::ReadWav(in, &mono, &rate)) x.bad = why, x.seconds = 0;
    else x.seconds = double(mono.size()) / rate;
  }
  if (x.bad.empty() && x.seconds > ws::kMostSeconds + 0.1) x.bad = "it is longer than 6 s (the game refuses it, it does not cut it)";
  return x;
}
// The .mp3 files' lengths, one after the other, while nothing is being played to the maker.
void MeasureSounds(bool busy) {
  if (!g_sound_measuring.empty()) {
    if (audio_out::State() == 0) return;
    SoundFacts& x = g_sound_facts[g_sound_measuring];
    if (audio_out::State() == 1) x.seconds = audio_out::Length();
    else x.seconds = 0, x.bad = "it can't be decoded here";
    if (x.bad.empty() && x.seconds > ws::kMostSeconds + 0.1) x.bad = "it is longer than 6 s (the game refuses it, it does not cut it)";
    g_sound_measuring.clear();
    audio_out::Unload();
  }
  if (busy) return;
  for (const auto& list : g_w.sound)
    for (const auto& f : list)
      if (SoundFacts& x = SoundOf(f); x.seconds < 0 && x.bad.empty()) return void((g_sound_measuring = f, audio_out::Load(f)));
}
// A sound's name in the mod: sound_hit.wav, sound_hit_2.mp3 ...
std::string SoundName(int k, size_t i) {
  return std::string(kSounds[k].key) + (i ? "_" + std::to_string(i + 1) : "") + Lower(Utf8(fs::path(g_w.sound[k][i]).extension().wstring()));
}
// The files that go into the mod, in order, as long as the mod's 24 seconds hold: (kind, index).
std::vector<std::pair<int, size_t>> SoundsKept(double* seconds = nullptr, int* left_out = nullptr) {
  std::vector<std::pair<int, size_t>> out;
  double total = 0;
  int dropped = 0;
  bool mp3 = false;
  for (int k = 0; k < kSoundEvents; ++k)
    for (size_t i = 0; i < g_w.sound[k].size() && i < ws::kMostFiles; ++i) {
      const SoundFacts& x = SoundOf(g_w.sound[k][i]);
      if (!x.bad.empty()) continue;
      const double len = std::max(x.seconds, 0.0);
      // (as the game's Read: a file that would go past 24 s is left out and adds nothing, a shorter one after it can
      // still fit. An .mp3 can decode a little longer in the game than the page's player says, so with one in the
      // mod the page stops half a second early - hctp-audio, 30 Dec)
      mp3 = mp3 || Lower(Utf8(fs::path(g_w.sound[k][i]).extension().wstring())) == ".mp3";
      if (total + len > ws::kMostSecondsMod - (mp3 ? 0.5 : 0.0)) { ++dropped; continue; }
      total += len, out.push_back({k, i});
    }
  if (seconds) *seconds = total;
  if (left_out) *left_out = dropped;
  return out;
}

// The weapon's icon (the user's 29 Dec, Extras' game side): Mods\Weapons\<folder>\icon.png, no manifest key - a PNG
// with transparency, square, at most 512 x 512 and 1 MB; made 256 x 256 here, the picture kept whole in the middle of
// the square. Shown only on the wheel under the ring (Extreme Rules); not part of the online check.
constexpr int kIconSize = 256;
constexpr size_t kIconMostBytes = 1048576;
struct IconMade {
  std::wstring from;
  Bytes png;
  Picture view;
  std::string error;
  bool corners = false;  // something is drawn in the square's corners (IconCorners)
};
IconMade g_icon;
// The wheel's slot takes the whole square, and a square picture's corners lie over the neighbouring weapons (Extras saw
// it in the game, 30 Dec): whether anything is drawn outside the circle that fits the square.
bool IconCorners(const Image& im) {
  if (im.w <= 0 || im.h <= 0 || im.rgba.size() < size_t(im.w) * im.h * 4) return false;
  size_t n = 0;
  for (int y = 0; y < im.h; ++y)
    for (int x = 0; x < im.w; ++x) {
      const float dx = (x + 0.5f) / im.w - 0.5f, dy = (y + 0.5f) / im.h - 0.5f;
      if (dx * dx + dy * dy > 0.25f && im.rgba[(size_t(y) * im.w + x) * 4 + 3] > 40) ++n;
    }
  return n > size_t(im.w) * im.h / 200;  // (a few stray points are not a corner)
}
const Bytes& IconPng() {
  if (g_w.icon.empty()) {
    if (!g_icon.from.empty() || (g_icon.view.Empty() && !g_w.icon_opened.empty())) {
      g_icon = IconMade();
      Image img;
      if (!g_w.icon_opened.empty() && svrfmt::LoadImageMemory(g_w.icon_opened.data(), g_w.icon_opened.size(), img))
        g_icon.corners = IconCorners(img), g_icon.view.Set(std::move(img));
    }
    return g_w.icon_opened;
  }
  if (g_icon.from == g_w.icon) return g_icon.png;
  g_icon = IconMade();
  g_icon.from = g_w.icon;
  Image src;
  if (!LoadPicture(g_w.icon, src) || src.w <= 0 || src.h <= 0) {
    g_icon.error = "the icon's picture can't be read";
    return g_icon.png;
  }
  const int side = std::max(src.w, src.h);
  Image sq;
  sq.w = sq.h = side;
  sq.rgba.assign(size_t(side) * side * 4, 0);
  const int ox = (side - src.w) / 2, oy = (side - src.h) / 2;
  for (int y = 0; y < src.h; ++y) std::memcpy(&sq.rgba[(size_t(oy + y) * side + ox) * 4], &src.rgba[size_t(y) * src.w * 4], size_t(src.w) * 4);
  Image out = side == kIconSize ? std::move(sq) : svrfmt::Resize(sq, kIconSize, kIconSize);
  const fs::path tmp = fs::temp_directory_path() / L"svr2011_mm_weapon_icon.png";
  std::error_code ec;
  if (!svrfmt::SavePng(Utf8(tmp.wstring()), out) || !svrfmt::ReadFile(PathStr(tmp), g_icon.png) || g_icon.png.empty()) g_icon.error = "the icon couldn't be made";
  else if (g_icon.png.size() > kIconMostBytes) g_icon.error = "the icon is over 1 MB as a PNG", g_icon.png.clear();
  fs::remove(tmp, ec);
  if (g_icon.error.empty()) g_icon.corners = IconCorners(out), g_icon.view.Set(std::move(out));
  return g_icon.png;
}

// What the page made of it.
struct Made {
  std::string state;  // (the state it was made from)
  std::shared_ptr<const Bytes> bare;  // without its hold
  std::string held;                   // (the hold `pack` was made with)
  Bytes pack;
  WeaponReport rep;
  std::string error;
  std::vector<BundleTexture> textures;
  Arena scene;
  bool shown = false;
};
Made g_made;
// (damage=: the game never reads the record's damage in a normal match (hctp-core, 26 Dec) - off until it counts)
constexpr bool kOwnDamage = true;  // (on as experimental since 31 Dec, the user's word: not tested in a match)
// A turn and place per state (the user's 29 Dec list, W4; the HCTP weapons chat's game side, branch weapon-pose): one
// manifest line  pose=floor 0 0 90; hold 10 0 0 0 0 5; ...; blend 8  - a state's name, then turn X Y Z in degrees and
// (optional) move X Y Z in cm, the same numbers as the page's hold, laid on top of what is built into the model. Drawn
// only; not part of the online check. Off until the game side is seen in a played test: the game reads the line only
// with SVR2011_TEST_WEAPON_POSE=1, and the same variable shows the section here.
constexpr bool kWeaponPose = true;  // (on as experimental since 31 Dec, the user's word: not tested in a match)
bool PoseOn() {
  static const bool test = _wgetenv(L"SVR2011_TEST_WEAPON_POSE") != nullptr;
  return kWeaponPose || test;
}
struct PoseState {
  const char* key;
  const char* name;
  const char* about;
};
constexpr PoseState kPoseStates[] = {
    {"floor", "Lying there", "It lies loose on the ground (also just landed)."},
    {"pickup", "Being picked up", "Somebody is picking it up."},
    {"hold", "In the hands, standing", "In somebody's hands while he stands, and every act that is none of the others."},
    {"walk", "In the hands, walking", "Not set: as standing."},
    {"run", "In the hands, running", "Not set: as walking."},
    {"swing", "Striking with it", "In his hands while he strikes."},
    {"throw", "Thrown, in the air", "He throws it and it flies; a dropped one that falls counts too."},
    {"setup", "Set up or leaning", "A chair set up, a ladder in the corner."},
};
constexpr int kPoseStateCount = int(sizeof kPoseStates / sizeof kPoseStates[0]);
struct Pose {
  bool on[kPoseStateCount] = {};
  float v[kPoseStateCount][6] = {};
  int blend = 8;
};
Pose PoseFromText(const std::string& text) {
  Pose p;
  for (size_t a = 0; a < text.size();) {
    size_t b = text.find(';', a);
    if (b == std::string::npos) b = text.size();
    char name[16] = {};
    float f[6] = {};
    const int n = std::sscanf(text.substr(a, b - a).c_str(), " %15s %f %f %f %f %f %f", name, &f[0], &f[1], &f[2], &f[3], &f[4], &f[5]);
    if (n >= 2 && !std::strcmp(name, "blend")) p.blend = std::clamp(int(f[0]), 0, 60);
    for (int s = 0; s < kPoseStateCount; ++s)
      if (n >= 4 && !std::strcmp(name, kPoseStates[s].key)) {
        p.on[s] = true;
        for (int k = 0; k < 6; ++k) p.v[s][k] = k < 3 ? f[k] : std::clamp(f[k], -200.0f, 200.0f);
      }
    a = b + 1;
  }
  return p;
}
std::string PoseText(const Pose& p) {
  std::string s;
  char b[128];
  for (int i = 0; i < kPoseStateCount; ++i) {
    if (!p.on[i]) continue;
    const bool moved = p.v[i][3] != 0 || p.v[i][4] != 0 || p.v[i][5] != 0;
    if (moved) std::snprintf(b, sizeof b, "%s %g %g %g %g %g %g", kPoseStates[i].key, p.v[i][0], p.v[i][1], p.v[i][2], p.v[i][3], p.v[i][4], p.v[i][5]);
    else std::snprintf(b, sizeof b, "%s %g %g %g", kPoseStates[i].key, p.v[i][0], p.v[i][1], p.v[i][2]);
    s += (s.empty() ? "" : "; ") + std::string(b);
  }
  if (!s.empty() && p.blend != 8) s += "; blend " + std::to_string(p.blend);
  return s;
}
// (weight= and hit1..5=: main's weapon_mods.cpp reads neither yet - a control that did nothing. Each on when its game
// row has passed (Main, 27 Dec 2026). An opened mod's values are kept and written back as they came.)
constexpr bool kOwnWeight = true;  // (on as experimental since 31 Dec, the user's word: not tested in a match)
constexpr bool kOwnHitArea = true;  // (on as experimental since 31 Dec, the user's word: not tested in a match)
bool g_show_stock = true, g_show_hits = true, g_in_hands = false;
int g_last_frame = -10;

std::vector<StockWeapon> g_stock;
std::wstring g_stock_for;
std::string g_stock_error;
std::set<int> g_grips;  // (the grips an Extreme Rules match has motions for; empty: m.pac couldn't be read)

std::wstring g_test_spec, g_test_save;

const COMDLG_FILTERSPEC kModelFilter[1] = {{L"3D model (*.fbx; *.obj)", L"*.fbx;*.obj"}};

const StockWeapon* Stock(int id) {
  for (const auto& s : g_stock)
    if (s.id == id) return &s;
  return nullptr;
}

std::string WeaponId();

void LoadStock() {
  if (g_stock_for == g_game) return;
  g_stock_for = g_game;
  g_stock.clear(), g_stock_error.clear(), g_grips.clear();
  g_made = Made();
  if (g_game.empty()) return;
  if (!StockWeapons(PathStr(fs::path(g_game) / L"pac" / L"bg" / L"bgEtc.pac"), g_stock, &g_stock_error)) Log("weapons: " + g_stock_error);
  // (what an Extreme Rules match loads: the weapons' motions, and the ladder's and table's with its rules')
  for (const char* name : {"WEAP", "RUWM"}) {
    Bytes entry;
    std::set<int> grips;
    if (ReadPacEntry(fs::path(g_game) / L"pac" / L"m.pac", name, entry, "MOT ")) grips = MotionGrips(entry);
    if (grips.empty()) {
      Log(std::string("weapons: no weapon motions read from m.pac MOT/") + name + " - no word on how a weapon is held");
      g_grips.clear();
      return;
    }
    g_grips.insert(grips.begin(), grips.end());
  }
  // (the sets the game makes itself at start: src/weapon_grip_bank.h)
  g_grips.insert({svr2011::kGripBat, svr2011::kGripExtinguisher, svr2011::kGripTire, svr2011::kGripDumbbell});
}

// Whether a match has a hold of its own for it (true when the files couldn't be read).
bool InHand(const StockWeapon& s) { return g_grips.empty() || g_grips.count(s.grip); }

// The weapon mods that are on besides this one (read again every 2 s).
int OtherWeaponMods() {
  static double next = -1;
  static int count = 0;
  static std::string for_id;
  static std::wstring for_game;
  const std::string id = WeaponId();
  if (ImGui::GetTime() < next && id == for_id && g_game == for_game) return count;
  next = ImGui::GetTime() + 2, for_id = id, for_game = g_game, count = 0;
  std::error_code ec;
  for (fs::directory_iterator it(fs::path(g_game) / L"Mods" / L"Weapons", ec), end; !ec && it != end; it.increment(ec))
    count += svr2011::IsModOn(*it) && Utf8(it->path().filename().wstring()) != id;
  return count;
}

std::string WeaponId() { return IdFrom(g_w.name[0] ? g_w.name : "weapon", "weapon"); }

// All that the model depends on (its name, hits, sounds and matches don't).
std::string ShapeText() {
  std::string s = std::to_string(g_w.base) + "|" + std::to_string(g_w.like) + "|" + std::to_string(g_w.stock) + "|" + Utf8(g_w.file) + "|" +
                  std::to_string(g_w.fit) + "|" + std::to_string(g_w.obj_unit) + "|" + std::to_string(g_w.picture_max) + "|" + std::to_string(g_w.opened.size());
  char b[160];
  std::snprintf(b, sizeof b, "|%g|%g %g %g|%g %g %g", g_w.size, g_w.turn[0], g_w.turn[1], g_w.turn[2], g_w.move[0], g_w.move[1], g_w.move[2]);
  s += b;
  for (const auto& [k, v] : g_w.pictures) s += "|" + k + "=" + Utf8(v);
  return s;
}

std::string HoldText() {
  char b[160];
  std::snprintf(b, sizeof b, "%g %g %g %g %g %g", g_w.hold.turn[0], g_w.hold.turn[1], g_w.hold.turn[2], g_w.hold.move[0], g_w.hold.move[1], g_w.hold.move[2]);
  return b;
}

// What it hits: its own spheres, else those of the weapon it acts like.
std::vector<std::array<float, 4>> HitSpheres() {
  const StockWeapon* like = Stock(g_w.like);
  return kOwnHitArea && g_w.own_hits ? g_w.hits : like ? like->spheres : std::vector<std::array<float, 4>>();
}

std::string PlayText() {
  char b[96];
  std::snprintf(b, sizeof b, "%g|%d|%d", g_w.damage, g_w.weight, int(g_w.own_hits));
  std::string s = b;
  for (const auto& h : g_w.hits) std::snprintf(b, sizeof b, "|%g %g %g %g", h[0], h[1], h[2], h[3]), s += b;
  return s;
}

// The manifest's lines for them (the game: src/weapon_mods.cpp). hit1..hit5 come all together: one given, the others are none.
std::string PlayLines() {
  char b[96];
  std::string s;
  if (!g_w.pose.empty()) s += "pose=" + g_w.pose + "\n";  // (also with the section hidden: an opened mod's line is written back)
  // (the game takes damage= / like='s own value, held to 0.1 - 3: nothing written at 100 %, or when like= has none)
  if (const StockWeapon* like = Stock(g_w.like); kOwnDamage && g_w.damage >= 0 && like && like->damage > 0 &&
                                                   std::fabs(g_w.damage / like->damage - 1) > 0.005f)
    std::snprintf(b, sizeof b, "damage=%g\n", g_w.damage), s += b;
  if (g_w.weight >= 0) s += "weight=" + std::to_string(g_w.weight) + "\n";
  if (g_w.own_hits)
    for (size_t i = 0; i < g_w.hits.size() && i < 5; ++i) {
      const auto& h = g_w.hits[i];
      std::snprintf(b, sizeof b, "hit%d=%g %g %g %g\n", int(i) + 1, h[0], h[1], h[2], h[3]), s += b;
    }
  return s;
}

// Spheres along the made model's longest side, as many as the weapon it acts like has.
void FitHits() {
  std::vector<PachEntry> kids;
  Model model;
  if (g_made.pack.empty() || !PachRead(Unpack(g_made.pack), kids)) return;
  for (const auto& k : kids)
    if (k.id == 0 && model.meshes.empty()) JboyRead(Unpack(k.data), model);
  float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
  for (const auto& m : model.meshes)
    for (const auto& v : m.verts)
      for (int k = 0; k < 3; ++k) lo[k] = std::min(lo[k], v.pos[k]), hi[k] = std::max(hi[k], v.pos[k]);
  if (hi[0] < lo[0]) return;
  int axis = 0;
  for (int k = 1; k < 3; ++k)
    if (hi[k] - lo[k] > hi[axis] - lo[axis]) axis = k;
  const StockWeapon* like = Stock(g_w.like);
  const float len = hi[axis] - lo[axis];
  const float thick = std::max(hi[(axis + 1) % 3] - lo[(axis + 1) % 3], hi[(axis + 2) % 3] - lo[(axis + 2) % 3]) / 2;
  int n = like && !like->spheres.empty() ? int(like->spheres.size()) : 2;
  const float r = std::max({thick, len / (2.0f * float(n)), 0.3f});
  n = std::clamp(int(len / (2 * r) + 0.999f), 1, n);  // (no more than cover it)
  g_w.hits.clear();
  for (int i = 0; i < n; ++i) {
    std::array<float, 4> h = {(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2, r};
    h[size_t(axis)] = lo[axis] + len * (float(i) + 0.5f) / float(n);
    g_w.hits.push_back(h);
  }
}

void ShowScene(bool aim) {
  const StockWeapon *like = Stock(g_w.like), *plain = Stock(87);
  float centre[3], reach = 1;
  // (the scene is kept by the 3D view: taken off it before it changes)
  editor::ClearView();
  g_made.shown = false;
  if (g_made.pack.empty() || !plain) return;
  const bool beside = g_show_stock && like && !(g_w.base == kStock && g_w.stock == g_w.like && g_w.pictures.empty() && !g_w.hold.Any());
  if (!WeaponScene(g_made.pack, beside ? &like->pack : nullptr, g_show_hits ? HitSpheres() : std::vector<std::array<float, 4>>(),
                   plain->pack, g_made.scene, centre, reach))
    return;
  editor::ViewArena(&g_made.scene, "Weapon", "", !aim);
  if (aim) editor::AimView(centre, std::max(4.0f, reach * 1.2f), 0.6f, 0.45f);
  g_made.shown = true;
}

// Makes the pack again when what it depends on changed (not while a slider is held).
void Make() {
  const std::string state = ShapeText();
  if (state == g_made.state && g_made.bare && g_made.held != HoldText()) {  // (only the hold: the model stays)
    g_made.held = HoldText();
    if (!HoldWeapon(*g_made.bare, g_w.hold, g_made.pack, &g_made.error)) g_made.pack.clear();
    if (!g_in_hands) ShowScene(false);
    return;
  }
  if (state == g_made.state || (ImGui::IsAnyItemActive() && !g_made.state.empty())) return;
  const bool first = g_made.pack.empty();
  const std::string was = g_made.state;
  editor::ClearView();
  g_made = Made();
  g_made.state = state;
  const StockWeapon *like = Stock(g_w.like), *plain = Stock(87), *stock = Stock(g_w.stock);
  if (!like || !plain || !stock) return;
  WeaponShape s;
  if (g_w.base == kFile) {
    std::error_code ec;
    if (g_w.file.empty() || !fs::exists(g_w.file, ec)) return;
    s.file = Utf8(g_w.file);
  }
  s.fit = g_w.fit, s.size = g_w.size, s.about_origin = g_w.fit && HeldAtOrigin(g_w.like), s.obj_unit_meters = g_w.obj_unit ? 0.01f : 1.0f, s.picture_max = g_w.picture_max;
  for (int k = 0; k < 3; ++k) s.turn[k] = g_w.turn[k], s.move[k] = g_w.move[k];
  for (const auto& [name, file] : g_w.pictures)
    if (!file.empty()) LoadPicture(file, s.pictures[name]);
  const Bytes& from = g_w.base == kOpened ? g_w.opened : g_w.base == kStock ? stock->pack : like->pack;
  if (!MakeWeapon(from, plain->pack, s, g_made.pack, g_made.rep, &g_made.error)) {
    g_made.pack.clear();
    return;
  }
  g_made.bare = std::make_shared<const Bytes>(g_made.pack);
  g_made.held = HoldText();
  if (!HoldWeapon(*g_made.bare, g_w.hold, g_made.pack, &g_made.error)) {
    g_made.pack.clear();
    return;
  }
  g_made.textures = WeaponTextures(g_made.pack);
  for (const auto& w : g_made.rep.warnings) Log("weapon: " + w);
  // (the camera stays where the player put it while the same model is worked on)
  ShowScene(first || was.substr(0, was.find('|', was.find('|', 2) + 1)) != state.substr(0, state.find('|', state.find('|', 2) + 1)));
}

void Problems(std::vector<Problem>& p) {
  std::error_code ec;
  if (g_game.empty()) {
    p.push_back(Error("A weapon is made from the game's own: set the game folder first."));
    return;
  }
  if (!g_stock_error.empty()) p.push_back(Error("The game's weapons can't be read: " + g_stock_error + "."));
  if (!g_w.name[0]) p.push_back(Error("Give the weapon a name."));
  if (g_w.base == kFile && g_w.file.empty()) p.push_back(Error("Pick the 3D model."));
  else if (g_w.base == kFile && !fs::exists(g_w.file, ec)) p.push_back(Error("The 3D model isn't there any more: " + Utf8(g_w.file)));
  if (!g_made.error.empty()) p.push_back(Error("The weapon can't be made: " + g_made.error + "."));
  for (const auto& [name, file] : g_w.pictures)
    if (!file.empty() && !fs::exists(file, ec)) p.push_back(Error("The picture for " + name + " isn't there any more: " + Utf8(file)));
  if (const int others = OtherWeaponMods(); others >= kWeaponModsMost)
    p.push_back(Warning(std::to_string(others) + " other weapon mods are on, and the game holds " + std::to_string(kWeaponModsMost) +
                        ": this one would be left out.", "Turn off or remove one you don't use."));
  if (const StockWeapon* like = Stock(g_w.like); like && g_w.pool != 2 && !InHand(*like))
    p.push_back(Warning("Acts like the " + like->name + ": in an Extreme Rules match it is held like the steel chair, so it doesn't sit in the hand (nor does the game's own).",
                        "The first ones under Acts like sit in the hand."));
  if (g_made.pack.empty()) return;
  const int kb = g_made.rep.kb;
  if (kb > kWeaponMaxKb)
    p.push_back(Error("It takes " + std::to_string(kb) + " KB, and " + std::to_string(kWeaponMaxKb) + " KB is the most for one weapon.",
                      "Use a model with less detail."));
  else if (kb > kWeaponWarnKb)
    p.push_back(Warning("It takes " + std::to_string(kb) + " KB of the " + std::to_string(kWeaponMatchKb) + " KB a match has for its weapons: few others fit beside it."));
  if (!g_made.rep.shrunk.empty())
    p.push_back(Warning(std::to_string(g_made.rep.shrunk.size()) + (g_made.rep.shrunk.size() == 1 ? " picture was" : " pictures were") +
                        " made smaller to keep the weapon light.").Note());
  for (const auto& w : g_made.rep.warnings) p.push_back(Warning("From the 3D file: " + w + "."));
}

bool FromStock() { return g_w.base == kStock || (g_w.base == kOpened && g_w.opened_stock); }

std::vector<ZipEntry> Files() {
  WeaponInfo i;
  i.id = WeaponId(), i.name = g_w.name, i.author = g_w.author, i.version = g_w.version[0] ? g_w.version : "1.0";
  i.like = g_w.like, i.break_hits = g_w.break_hits, i.sounds = g_w.sounds;
  i.extreme = g_w.pool != 2, i.backstage = g_w.pool != 1;
  i.stock = FromStock();
  std::string m = WeaponManifest(i) + PlayLines();
  std::vector<ZipEntry> sounds;
  {  // (its own sounds: the files beside weapon.pac, an event's names on one line with commas)
    std::string line[kSoundEvents];
    for (const auto& [k, i] : SoundsKept()) {
      Bytes d;
      if (!ReadFile(Utf8(g_w.sound[k][i]), d) || d.empty()) continue;
      const std::string name = SoundName(k, i);
      line[k] += (line[k].empty() ? "" : ",") + name;
      sounds.push_back({name, std::move(d)});
    }
    for (int k = 0; k < kSoundEvents; ++k)
      if (!line[k].empty()) m += std::string(kSounds[k].key) + "=" + line[k] + "\n";
  }
  m += MadeWith();
  std::vector<ZipEntry> files = {{"manifest.txt", Bytes(m.begin(), m.end())}, {"weapon.pac", g_made.pack}};
  if (const Bytes& icon = IconPng(); !icon.empty()) files.push_back({"icon.png", icon});
  for (auto& f : sounds) files.push_back(std::move(f));
  return files;
}

bool Ready() {
  // (an .mp3's length is known only once the page's player has decoded it: until then the page can't say whether the
  // game would take it, so nothing is saved or installed - Main, 30 Dec: what the page promises is always true)
  for (const auto& list : g_w.sound)
    for (const auto& f : list)
      if (const SoundFacts& x = SoundOf(f); x.bad.empty() && x.seconds < 0) {
        Status("Still measuring the length of " + Utf8(fs::path(f).filename().wstring()) + ": try again in a moment.");
        return false;
      }
  if (!g_made.pack.empty() && g_made.state == ShapeText() && g_made.held == HoldText()) return true;
  Status("The weapon isn't made yet.");
  return false;
}

void SavePack() {
  if (!Ready()) return;
  const std::wstring f = PickFile(true, L"Save the weapon", kModFilter, 1, L"svrmod", (Wide(WeaponId()) + L".svrmod").c_str());
  if (f.empty()) return;
  if (WriteFile(Utf8(f), ZipWrite(Files()))) Status("Saved " + Utf8(f) + " (add it in the launcher's Mods tab with +).");
  else Status("The weapon could not be written.");
}

void InstallPack() {
  if (!Ready()) return;
  const fs::path dir = fs::path(g_game) / L"Mods" / L"Weapons" / fs::u8path(WeaponId());
  std::string why;
  if (!InstallModFiles(dir, Files(), &why)) {
    Status("Not installed: " + why);
    return;
  }
  Status("Installed: turn it on under OPTIONS - WEAPONS from the next game start (" + PathStr(dir) + ").");
}

void TestRun() {
  if (g_test_spec.empty() || Busy()) return;
  Bytes d;
  const std::wstring spec = g_test_spec;
  g_test_spec.clear();
  if (!ReadFile(Utf8(spec), d)) {
    Log("test: no weapon spec");
    PostMessageW(g_wnd, WM_CLOSE, 0, 0);
    return;
  }
  const std::string s(d.begin(), d.end());
  for (size_t at = 0; at < s.size();) {
    size_t e = s.find('\n', at);
    if (e == std::string::npos) e = s.size();
    std::string line = s.substr(at, e - at);
    at = e + 1;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
    if (k == "name") std::snprintf(g_w.name, sizeof g_w.name, "%s", v.c_str());
    else if (k == "like") g_w.like = std::atoi(v.c_str());
    else if (k == "stock") g_w.base = kStock, g_w.stock = std::atoi(v.c_str());
    else if (k == "file") g_w.base = kFile, g_w.file = Wide(v);
    else if (k == "size") g_w.size = float(std::atof(v.c_str()));
    else if (k == "turn") std::sscanf(v.c_str(), "%f %f %f", &g_w.turn[0], &g_w.turn[1], &g_w.turn[2]);
    else if (k == "hold") std::sscanf(v.c_str(), "%f %f %f %f %f %f", &g_w.hold.turn[0], &g_w.hold.turn[1], &g_w.hold.turn[2], &g_w.hold.move[0], &g_w.hold.move[1], &g_w.hold.move[2]);
    else if (k == "view") g_in_hands = true, weapon_view::TestStart(v);
    else if (k == "hits") g_w.break_hits = std::atoi(v.c_str());
    else if (k == "icon") g_w.icon = Wide(v);  // (a picture file: the Icon section)
    else if (k == "sounds") g_w.sounds = std::atoi(v.c_str());
    else if (k.rfind("sound_", 0) == 0) {  // (sound_hit=<file> ...: a sound of its own, as the row's picker sets it)
      for (int i = 0; i < kSoundEvents; ++i)
        if (k == kSounds[i].key)
          for (const auto& f : ws::Names(v))
            if (g_w.sound[i].size() < ws::kMostFiles) g_w.sound[i].push_back(Wide(f));  // (several with commas between; four at most, as the picker)
    }
    else if (k == "damage") g_w.damage = float(std::atof(v.c_str()));
    else if (k == "weight") g_w.weight = std::atoi(v.c_str());
    else if (k == "hit") {
      std::array<float, 4> h{};
      if (std::sscanf(v.c_str(), "%f %f %f %f", &h[0], &h[1], &h[2], &h[3]) == 4 && g_w.hits.size() < 5) g_w.own_hits = true, g_w.hits.push_back(h);
    }
    else if (k == "pool") g_w.pool = std::atoi(v.c_str());
    else if (k.rfind("picture.", 0) == 0) g_w.pictures[k.substr(8)] = Wide(v);
  }
  Touch();
  if (g_test_save.empty()) return;  // (only filled in: for a shot of the page)
  const std::wstring save = g_test_save;
  g_test_save.clear();
  LoadStock();
  Make();
  std::vector<Problem> p;
  Problems(p);
  for (const auto& x : p) Log(std::string("test: ") + (x.error ? "ERROR " : "warning ") + x.text);
  Log("test: weapon " + std::to_string(g_made.rep.kb) + " KB, " + std::to_string(g_made.rep.verts) + " vertices, " + std::to_string(g_made.rep.triangles) + " triangles");
  if (!ErrorCount(p)) {
    if (save == L"install") InstallPack();
    else if (WriteFile(Utf8(save), ZipWrite(Files()))) Log("test: saved " + Utf8(save));
  }
  PostMessageW(g_wnd, WM_CLOSE, 0, 0);
}

// Acts like: the ones held in the hand first, the kendo stick on top; the others are marked.
void LikeCombo() {
  static const int kFirst[] = {88, 102, 90, 60, 89, 87};
  const char* now = ActsLikeName(g_w.like);
  if (!ImGui::BeginCombo("Acts like", now ? now : "")) return;
  auto row = [&](const StockWeapon& s) {
    const std::string text = s.name + (InHand(s) ? "" : "  (not in the hand)");
    if (ImGui::Selectable(text.c_str(), s.id == g_w.like)) g_w.like = s.id, Touch();
  };
  auto first = [](int id) { return std::find(std::begin(kFirst), std::end(kFirst), id) != std::end(kFirst); };
  for (int id : kFirst)
    if (const StockWeapon* s = Stock(id); s && InHand(*s)) row(*s);
  for (const auto& s : g_stock)
    if (InHand(s) && !first(s.id)) row(s);
  bool line = false;
  for (const auto& s : g_stock) {
    if (InHand(s)) continue;
    if (!line) ImGui::Separator(), line = true;
    row(s);
  }
  ImGui::EndCombo();
}

bool WeaponCombo(const char* label, int& id, const char* none = nullptr) {
  bool changed = false;
  const char* now = ActsLikeName(id);
  if (ImGui::BeginCombo(label, now ? now : none ? none : "")) {
    if (none && ImGui::Selectable(none, !id)) id = 0, changed = true;
    for (const auto& s : g_stock)
      if (ImGui::Selectable(s.name.c_str(), s.id == id)) id = s.id, changed = true;
    ImGui::EndCombo();
  }
  if (changed) Touch();
  return changed;
}

// ---- the Blender link (blender_link.h): the weapon it acts like goes to Blender as a template; the model made over
// it comes back as this page's 3D model, through the same import a picked file takes.
void TemplateToBlender() {
  const StockWeapon *like = Stock(g_w.like), *plain = Stock(87);
  if (!like || !plain) return Status("The game's weapons aren't read yet: set the game folder first.");
  const std::wstring job = blender_link::NewJob("weapon");
  if (job.empty()) return Status("The Mods folder can't be written to.");
  Arena scene;
  float centre[3], reach = 1;
  std::string path, err;
  if (!WeaponScene(like->pack, nullptr, {}, plain->pack, scene, centre, reach) ||
      !ExportObjectObj(scene, 0, {}, Utf8(job), &path, &err, "template"))
    return Status("The template could not be written" + (err.empty() ? std::string(".") : ": " + err));
  using blender_link::Quote;
  if (!blender_link::SendWhenPaired("weapon.open", "{\"job\":" + Quote(blender_link::JobName(job)) + ",\"folder\":" + Quote(Utf8(job)) + ",\"model\":" +
                                                       Quote(Utf8(fs::path(Wide(path)).filename().wstring())) + ",\"name\":" + Quote(like->name) + "}"))
    return;  // (the status line says why)
  Status("The " + like->name + " goes to Blender as a template.");
}

void TakeFromBlender(const blender_link::Request& rq, std::function<void(blender_link::Reply)> done) {
  const std::wstring f = blender_link::JobFile(rq.job, rq.args["model"].Str());
  std::error_code ec;
  std::string ext = Utf8(fs::path(f).extension().wstring());
  for (auto& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
  if (f.empty() || !fs::is_regular_file(f, ec) || (ext != ".fbx" && ext != ".obj"))
    return done({false, "", "The model did not arrive (an .fbx or .obj in the job folder)."});
  if (Busy()) return done({false, "", "The Mod Maker is busy: send it again when its job has finished."});
  // what it replaces is kept
  std::string kept;
  if (g_w.base == kFile && !g_w.file.empty() && fs::is_regular_file(g_w.file, ec) && fs::path(g_w.file) != fs::path(f)) {
    const fs::path to = fs::path(rq.job) / L"before" / fs::path(g_w.file).filename();
    if (fs::copy_file(g_w.file, to, fs::copy_options::overwrite_existing, ec)) kept = PathStr(to);
  }
  g_w.base = kFile, g_w.file = f, g_w.pictures.clear();
  Touch();
  GoTo(PageId::kWeapon);
  LoadStock();
  Make();
  std::vector<Problem> p;
  Problems(p);
  std::string issues;
  for (const auto& x : p) {
    if (x.text == "Give the weapon a name.") continue;  // (the page's business, not the model's)
    issues += std::string(issues.empty() ? "" : ",") + "{\"level\":" + (x.error ? "2" : "1") + ",\"text\":" + blender_link::Quote(x.text) +
              ",\"fix\":" + blender_link::Quote(x.fix) + "}";
  }
  char sum[160] = "";
  if (!g_made.pack.empty())
    std::snprintf(sum, sizeof sum, "%d KB, %d vertices, %d triangles", g_made.rep.kb, int(g_made.rep.verts), int(g_made.rep.triangles));
  Status(g_made.pack.empty() ? "Blender sent a weapon model, but it can't be made (see Problems)." : "Blender sent a weapon model: it is on the Weapons page.");
  done({true, "\"issues\":[" + issues + "],\"made\":" + (g_made.pack.empty() ? "false" : "true") + ",\"summary\":" + blender_link::Quote(sum) +
                  ",\"kept\":" + blender_link::Quote(kept), ""});
}

void DrawModel() {
  ImGui::SeparatorText("The model");
  if (ImGui::RadioButton("One of the game's weapons", g_w.base == kStock)) g_w.base = kStock, g_w.pictures.clear(), Touch();
  ImGui::SameLine();
  if (ImGui::RadioButton("My own 3D model", g_w.base == kFile) && g_w.base != kFile) {
    if (g_w.base == kStock && g_w.like == g_w.stock) g_w.like = kWeaponFileLike;  // (not picked by the player)
    g_w.base = kFile, g_w.pictures.clear(), Touch();
  }
  if (!g_w.opened.empty()) {
    if (ImGui::RadioButton("The opened mod's model", g_w.base == kOpened)) g_w.base = kOpened, g_w.pictures.clear(), Touch();
  }
  if (g_w.base == kStock) {
    ImGui::SetNextItemWidth(260 * g_scale);
    const bool same = g_w.stock == g_w.like;
    if (WeaponCombo("Weapon", g_w.stock)) {
      g_w.pictures.clear();
      if (same) g_w.like = g_w.stock;  // (it goes on acting like itself until the player says otherwise)
    }
    ImGui::TextWrapped("Give it new pictures below.");
  } else if (g_w.base == kFile) {
    if (ImGui::Button("Model (.fbx, .obj)...", ImVec2(180 * g_scale, 0))) {
      const std::wstring f = PickFile(false, L"The weapon's 3D model", kModelFilter, 1);
      if (!f.empty()) g_w.file = f, g_w.pictures.clear(), Touch();
    }
    ImGui::SameLine();
    ImGui::TextUnformatted(g_w.file.empty() ? "none" : Utf8(fs::path(g_w.file).filename().wstring()).c_str());
    if (blender_link::Listening()) {  // (the Blender link is on: docs/BLENDER_COMPANION.md)
      if (ImGui::Button("Template to Blender", ImVec2(180 * g_scale, 0))) TemplateToBlender();
      Hint("Opens the weapon it acts like in Blender, as a guide for size and direction. Model yours over it there, "
           "then press Send back to Mod Maker in Blender's SvR 2011 tab.");
    }
    if (ImGui::Checkbox("Lay it over the weapon it acts like", &g_w.fit)) Touch();
    Hint("The same length, direction and place as that weapon, so the hands hold it. Off: as it is in the file.");
    const std::string ext = Utf8(fs::path(g_w.file).extension().wstring());
    if (!g_w.fit && (ext == ".obj" || ext == ".OBJ")) {
      ImGui::SetNextItemWidth(160 * g_scale);
      if (ImGui::Combo("The file is in", &g_w.obj_unit, "metres\0centimetres\0")) Touch();
    }
    ImGui::SetNextItemWidth(260 * g_scale);
    float percent = g_w.size * 100;
    if (ImGui::SliderFloat("Size", &percent, 25, 300, "%.0f %%")) g_w.size = percent / 100, Touch();
    static const char* kTurn[] = {"Turn X", "Turn Y", "Turn Z"};
    for (int k = 0; k < 3; ++k) {
      ImGui::PushID(k);
      ImGui::SetNextItemWidth(260 * g_scale);
      if (ImGui::SliderFloat(kTurn[k], &g_w.turn[k], -180, 180, "%.0f degrees")) Touch();
      ImGui::SameLine();
      if (ImGui::SmallButton("+90")) g_w.turn[k] = g_w.turn[k] >= 90.5f ? g_w.turn[k] - 270 : g_w.turn[k] + 90, Touch();
      ImGui::PopID();
    }
    ImGui::SetNextItemWidth(260 * g_scale);
    if (ImGui::DragFloat3("Move (cm)", g_w.move, 0.5f, -200, 200, "%.1f")) Touch();
    if (ImGui::SmallButton("Swap its ends")) {  // (half a turn about a side across its length)
      const StockWeapon* like = Stock(g_w.like);
      float& t = g_w.turn[like && like->axis == 1 ? 0 : 1];
      t += t > 0 ? -180 : 180, Touch();
    }
    Hint("The other end in the hand. The game's weapon beside it shows which end that is.");
    if (ImGui::SmallButton("Put it back")) {
      g_w.size = 1;
      for (int k = 0; k < 3; ++k) g_w.turn[k] = g_w.move[k] = 0;
      Touch();
    }
    ImGui::TextDisabled("When it breaks it disappears: it leaves no pieces.");
  }
}

// A weapon picture as it is in the mod now, for the Pictures rows (the user's 29 Dec: a preview and an Export button).
struct PictureView {
  size_t size = 0;
  unsigned sum = 0;
  Picture pic;
};
std::map<std::string, PictureView> g_picture_views;
Picture& PictureViewOf(const std::string& name, const Bytes& dds) {
  unsigned sum = 0;
  for (size_t k = 0; k < dds.size(); k += std::max<size_t>(1, dds.size() / 257)) sum = sum * 31 + dds[k];
  PictureView& v = g_picture_views[name];
  if (v.size != dds.size() || v.sum != sum || (v.pic.Empty() && !dds.empty())) {
    v.size = dds.size(), v.sum = sum;
    Image img;
    if (svrfmt::DdsDecode(dds, img)) v.pic.Set(std::move(img));
    else v.pic.Clear();
  }
  return v.pic;
}

void DrawPictures() {
  if (g_made.textures.empty()) return;
  ImGui::SeparatorText("Pictures");
  for (const auto& t : g_made.textures) {
    ImGui::PushID(t.name.c_str());
    DdsInfo i;
    DdsInfoOf(t.data, i);
    const auto it = g_w.pictures.find(t.name);
    Picture& view = PictureViewOf(t.name, t.data);
    const float thumb = 56 * g_scale;
    ImGui::BeginGroup();  // (one item: Picture::Draw ends with an empty line under the picture, which put the buttons below it and took the hover)
    if (view.Empty()) ImGui::Dummy(ImVec2(thumb, thumb));
    else view.Draw(thumb, thumb);
    ImGui::EndGroup();
    if (!view.Empty() && ImGui::IsItemHovered()) {  // (hover: the picture at a size to see)
      ImGui::BeginTooltip();
      view.Draw(320 * g_scale, 320 * g_scale);
      ImGui::EndTooltip();
    }
    ImGui::SameLine();
    ImGui::BeginGroup();
    if (ImGui::Button("Picture...", ImVec2(110 * g_scale, 0))) {
      const std::wstring f = PickFile(false, L"The weapon's picture", kPictureFilter, 1);
      if (!f.empty()) g_w.pictures[t.name] = f, Touch();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(view.Empty());
    if (ImGui::Button("Export...", ImVec2(90 * g_scale, 0))) {  // (as a PNG: to paint over, then Picture... takes it back)
      const COMDLG_FILTERSPEC spec[] = {{L"PNG picture", L"*.png"}};
      const std::wstring f = PickFile(true, L"Export the picture", spec, 1, L"png", (Wide(t.name) + L".png").c_str());
      if (!f.empty()) Status(svrfmt::SavePng(Utf8(f), view.image) ? "Saved " + Utf8(f) + ". Paint it, then give it back with Picture..."
                                                         : "The picture couldn't be written there.");
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
      ImGui::SetTooltip(view.Empty() ? "This picture's format can't be shown here." : "Save this picture as a PNG to paint over.");
    const bool own = it != g_w.pictures.end();
    ImGui::Text("%s  (%d x %d)  %s", t.name.c_str(), i.w, i.h, own ? Utf8(fs::path(it->second).filename().wstring()).c_str() : "");
    if (own) {
      ImGui::SameLine();
      if (ImGui::SmallButton("Clear")) g_w.pictures.erase(it), Touch();
    }
    ImGui::EndGroup();
    ImGui::PopID();
  }
  if (FromStock()) return;
  static const int kMost[] = {0, 512, 256, 128};
  int at = 0;
  for (int k = 0; k < 4; ++k)
    if (kMost[k] == g_w.picture_max) at = k;
  ImGui::SetNextItemWidth(260 * g_scale);
  if (ImGui::Combo("Picture size", &at, "As big as fits\0" "At most 512\0" "At most 256\0" "At most 128\0")) g_w.picture_max = kMost[at], Touch();
}

void DrawPose() {
  if (!PoseOn()) return;
  ImGui::SeparatorText("Turn and place per state (experimental)");
  ImGui::PushTextWrapPos(0);  // (to the pane's edge: a fixed width ran under the scroll bar on a narrow pane)
  ImGui::TextDisabled("The turn and position above hold for every state. Here a state gets an extra turn of its own on top, "
                      "for example lying flat on the ground but upright in the hand. It changes only how the weapon is drawn: "
                      "where it hits and where the hands are stay the same, and the hands don't follow a turned weapon.");
  ImGui::PopTextWrapPos();
  Pose p = PoseFromText(g_w.pose);
  bool changed = false;
  for (int i = 0; i < kPoseStateCount; ++i) {
    ImGui::PushID(i);
    changed |= ImGui::Checkbox(kPoseStates[i].name, &p.on[i]);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", kPoseStates[i].about);
    if (p.on[i]) {
      ImGui::Indent(28 * g_scale);
      ImGui::SetNextItemWidth(300 * g_scale);
      changed |= ImGui::DragFloat3("Turn X Y Z (degrees)", p.v[i], 1.0f, -360, 360, "%.0f");
      ImGui::SetNextItemWidth(300 * g_scale);
      changed |= ImGui::DragFloat3("Move X Y Z (cm)", p.v[i] + 3, 0.5f, -200, 200, "%.1f");
      ImGui::Unindent(28 * g_scale);
    }
    ImGui::PopID();
  }
  ImGui::SetNextItemWidth(160 * g_scale);
  changed |= ImGui::SliderInt("Change between states (60 = one second)", &p.blend, 0, 60);
  if (changed) g_w.pose = PoseText(p), Touch();
}

void DrawIcon() {
  ImGui::SeparatorText("Icon");
  const Bytes& png = IconPng();
  const float thumb = 72 * g_scale;
  const ImVec2 at = ImGui::GetCursorScreenPos();
  if (g_icon.view.Empty()) {
    ImGui::Dummy(ImVec2(thumb, thumb));
    ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), IM_COL32(110, 110, 110, 255));
  } else {
    g_icon.view.Draw(thumb, thumb);
  }
  {  // (the part that is safe on the wheel: the circle; the corners lie over the neighbours)
    ImGui::GetWindowDrawList()->AddCircle(ImVec2(at.x + thumb / 2, at.y + thumb / 2), thumb / 2, g_icon.corners ? IM_COL32(255, 190, 80, 255) : IM_COL32(150, 150, 150, 200), 48, 1.5f * g_scale);
  }
  ImGui::SameLine();
  ImGui::BeginGroup();
  if (ImGui::Button("Icon picture...", ImVec2(140 * g_scale, 0))) {
    const std::wstring f = PickFile(false, L"The weapon's icon", kPictureFilter, 1);
    if (!f.empty()) g_w.icon = f, g_w.icon_opened.clear(), Touch();
  }
  if (!g_w.icon.empty() || !g_w.icon_opened.empty()) {
    ImGui::SameLine();
    if (ImGui::SmallButton("Clear##icon")) g_w.icon.clear(), g_w.icon_opened.clear(), g_icon = IconMade(), Touch();
  }
  if (!g_icon.error.empty()) ImGui::TextColored(kBad, "%s.", g_icon.error.c_str());
  else if (!png.empty()) ImGui::TextDisabled("%s  (%d KB in the mod)", g_w.icon.empty() ? "the opened mod's icon" : Utf8(fs::path(g_w.icon).filename().wstring()).c_str(), int(png.size() / 1024));
  ImGui::PushTextWrapPos(0);  // (to the pane's edge: a fixed width ran under the scroll bar on a narrow pane)
  if (g_icon.corners && g_icon.error.empty())
    ImGui::TextColored(kWarn, "The picture reaches into the square's corners: on the wheel they lie over the weapons beside it. Keep it inside the circle and leave the corners see-through.");
  ImGui::TextDisabled("The weapon's picture on the wheel under the ring (Extreme Rules). Any picture will do: it is made a square "
                      "256 x 256 PNG here (the game takes a square PNG up to 512 x 512 and 1 MB). Transparent background, keep the "
                      "corners clear. The top of the picture points outwards on the wheel, so at the bottom it shows upside down, as "
                      "the game's own do. Without one the game shows the picture of the weapon it acts like. Game versions before "
                      "2.3.0 ignore it.");
  ImGui::PopTextWrapPos();
  ImGui::EndGroup();
}

void DrawPlay() {
  ImGui::SeparatorText("In a match");
  ImGui::SetNextItemWidth(260 * g_scale);
  LikeCombo();
  Hint("How it is held and swung, how heavy it is, how much it hurts and what it hits (the rings in the view).");
  const StockWeapon* like = Stock(g_w.like);
  // Thrown with B in a normal match: the game's own rule (svrfmt::CanBeThrown, as src/weapon_mods.cpp asks it), on the
  // weapon as made. Worked out again only when the weapon or what it acts like changed.
  if (!g_made.pack.empty() && like) {
    static std::string for_state, text;
    static bool can = false;
    const std::string state = g_made.state + "|" + std::to_string(g_w.like);
    if (state != for_state) {
      for_state = state;
      const char* why = nullptr;
      can = CanBeThrown(g_w.like, Unpack(g_made.pack), &why);
      text = can ? "Can be thrown with B"
             : !why ? "Can't be thrown: the game doesn't throw the " + like->name
             : std::string(why) == "model" ? "Can't be thrown: its model can't be read"
             : "Can't be thrown: its model has no bone " + std::string(why);
    }
    {  // (a tick or a cross in front, drawn: the user's 29 Dec - the line alone did not read as yes or no)
      const float sz = ImGui::GetTextLineHeight();
      const ImVec2 p = ImGui::GetCursorScreenPos();
      ImDrawList* dl = ImGui::GetWindowDrawList();
      const ImU32 col = can ? IM_COL32(90, 210, 110, 255) : IM_COL32(217, 166, 64, 255);
      const float t = std::max(1.5f, sz * 0.12f);
      if (can) {
        const ImVec2 pts[3] = {{p.x + sz * 0.12f, p.y + sz * 0.55f}, {p.x + sz * 0.40f, p.y + sz * 0.82f}, {p.x + sz * 0.90f, p.y + sz * 0.20f}};
        dl->AddPolyline(pts, 3, col, 0, t);
      } else {
        dl->AddLine(ImVec2(p.x + sz * 0.18f, p.y + sz * 0.22f), ImVec2(p.x + sz * 0.82f, p.y + sz * 0.84f), col, t);
        dl->AddLine(ImVec2(p.x + sz * 0.82f, p.y + sz * 0.22f), ImVec2(p.x + sz * 0.18f, p.y + sz * 0.84f), col, t);
      }
      ImGui::Dummy(ImVec2(sz, sz));
      ImGui::SameLine(0, 6 * g_scale);
    }
    if (can) ImGui::TextColored(ImVec4(0.55f, 0.85f, 0.6f, 1), "%s", text.c_str());
    else ImGui::TextColored(ImVec4(0.85f, 0.65f, 0.25f, 1), "%s", text.c_str());
    Hint(can ? "In a normal match, as the game throws the weapon it acts like."
             : "It still works as a weapon: it stays in the hand when B is pressed. A model made from a 3D file keeps the bones of the weapon it acts like.");
  }
  bool own = g_w.break_hits >= 0;
  if (ImGui::Checkbox("Its own hits before it breaks", &own)) g_w.break_hits = own ? (like ? like->hits : 0) : -1, Touch();
  if (own) {
    ImGui::SetNextItemWidth(160 * g_scale);
    if (ImGui::InputInt("Hits (0: never breaks)", &g_w.break_hits)) g_w.break_hits = std::clamp(g_w.break_hits, 0, 99), Touch();
  } else if (like) {
    ImGui::SameLine();
    if (like->hits) ImGui::TextDisabled("(as the %s: %d)", like->name.c_str(), like->hits);
    else ImGui::TextDisabled("(as the %s: never breaks)", like->name.c_str());
  }
  // (what a hit takes, shown against the weapon it acts like)
  own = g_w.damage >= 0;
  if (!kOwnDamage || !like || like->damage <= 0) g_w.damage = -1;  // (a weapon with no damage of its own, the drink cup: as today)
  else if (ImGui::Checkbox("Its own damage (experimental)", &own)) g_w.damage = own ? (like ? like->damage : 0) : -1, Touch();
  if (own) {
    ImGui::SetNextItemWidth(160 * g_scale);
    if (like && like->damage > 0) {
      float pct = g_w.damage / like->damage * 100;
      if (ImGui::SliderFloat("of the game's", &pct, 10, 300, "%.0f%%", ImGuiSliderFlags_AlwaysClamp)) g_w.damage = like->damage * pct / 100, Touch();
      Hint("How hard a blow with it hurts, against the weapon it acts like (the game holds it between 10% and 300%). A throw hurts by the same percentage.");
    }
  } else if (like && kOwnDamage && like->damage > 0) {
    ImGui::SameLine();
    ImGui::TextDisabled("(as the %s)", like->name.c_str());
  } else if (like && kOwnDamage) {  // (the game sets damage= against like='s own number: with none there is nothing to set it against)
    ImGui::TextDisabled("The %s does no damage of its own, so a weapon that acts like it has none to change.", like->name.c_str());
  }
  int weight = g_w.weight + 1;
  if (kOwnWeight) {
    ImGui::SetNextItemWidth(260 * g_scale);
    if (ImGui::Combo("How tiring (experimental)", &weight, "As the weapon it acts like\0Light\0Medium\0Heavy\0")) g_w.weight = weight - 1, Touch();
    Hint("How much stamina it costs to use. It doesn't change how far it flies or how hard it hits.");
    static const char* const kWeight[4] = {"light", "medium", "heavy", "not carried"};
    if (like && g_w.weight < 0) ImGui::SameLine(), ImGui::TextDisabled("(the %s: %s)", like->name.c_str(), kWeight[std::clamp(like->weight, 0, 3)]);
  }
  if (kOwnHitArea && ImGui::Checkbox("Its own hit area (experimental)", &g_w.own_hits)) {
    if (g_w.own_hits && g_w.hits.empty()) g_w.hits = like ? like->spheres : std::vector<std::array<float, 4>>();
    Touch();
    if (!g_in_hands) ShowScene(false);
  }
  if (kOwnHitArea) Hint("Where a swing lands: the rings in the view. The game's weapon's rings may not cover a longer or shorter model.");
  if (kOwnHitArea && g_w.own_hits) {
    bool changed = false;
    if (ImGui::SmallButton("Fit to my model")) FitHits(), changed = true;
    ImGui::SameLine();
    if (ImGui::SmallButton("As the game's") && like) g_w.hits = like->spheres, changed = true;
    for (size_t i = 0; i < g_w.hits.size(); ++i) {
      ImGui::PushID(int(i) + 500);
      auto& h = g_w.hits[i];
      float cm[4] = {h[0] * 10, h[1] * 10, h[2] * 10, h[3] * 10};  // (a model unit is 10 cm)
      ImGui::SetNextItemWidth(260 * g_scale);
      if (ImGui::DragFloat4("##hit", cm, 0.5f, -500, 500, "%.1f")) {
        for (int k = 0; k < 3; ++k) cm[k] = std::clamp(cm[k], -500.0f, 500.0f);  // (the game: within 50 units, a ring of 0.1 to 30)
        cm[3] = std::clamp(cm[3], 1.0f, 300.0f);
        for (int k = 0; k < 4; ++k) h[size_t(k)] = cm[k] / 10;
        changed = true;
      }
      ImGui::SameLine();
      if (ImGui::SmallButton("Remove") && g_w.hits.size() > 1) g_w.hits.erase(g_w.hits.begin() + long(i)), changed = true;
      ImGui::PopID();
    }
    ImGui::TextDisabled("Each ring: across, up, along, size (cm).");
    if (g_w.hits.size() < 5) {
      ImGui::SameLine();
      if (ImGui::SmallButton("Add a ring")) g_w.hits.push_back(g_w.hits.empty() ? std::array<float, 4>{0, 0, 0, 1} : g_w.hits.back()), changed = true;
    }
    if (changed) {
      Touch();
      if (!g_in_hands) ShowScene(false);
    }
  }
  ImGui::SetNextItemWidth(260 * g_scale);
  WeaponCombo("Sounds of", g_w.sounds, "The weapon it acts like");
  Hint("What it sounds like when it hits, lands and breaks.");
  {
    static std::wstring playing;  // (the file being played to the maker)
    static bool started = false;  // (it has been: standing still then means its end)
    if (!playing.empty() && audio_out::State() == 1 && !audio_out::Playing()) {
      if (!started) audio_out::Play(0), started = true;
      else playing.clear();
    }
    if (!playing.empty() && audio_out::State() == -1) playing.clear();
    MeasureSounds(!playing.empty());
    if (OwnSoundsOn()) {  // its own sounds: an event a block, up to four files each
      const std::vector<std::pair<int, size_t>> kept = SoundsKept();
      for (int k = 0; k < kSoundEvents; ++k) {
        ImGui::PushID(k);
        auto& list = g_w.sound[k];
        ImGui::BeginDisabled(list.size() >= ws::kMostFiles);
        if (ImGui::Button((std::string(kSounds[k].label) + "...").c_str(), ImVec2(190 * g_scale, 0))) {
          static const COMDLG_FILTERSPEC filter[1] = {{L"Sounds (*.wav, *.mp3)", L"*.wav;*.mp3"}};
          const std::wstring f = PickFile(false, L"A sound of the weapon's own", filter, 1);
          if (!f.empty()) list.push_back(f), g_sound_facts.erase(f), Touch();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (list.empty()) ImGui::TextDisabled("none: the sound of the weapon it sounds like");
        else ImGui::TextDisabled(list.size() >= ws::kMostFiles ? "four files: the most. They are played in turn." : list.size() > 1 ? "played in turn; up to four" : "add up to four: they are played in turn");
        for (size_t i = 0; i < list.size(); ++i) {
          ImGui::PushID(int(i));
          const std::wstring f = list[i];
          const SoundFacts& x = SoundOf(f);
          ImGui::Indent(24 * g_scale);
          if (ImGui::SmallButton(playing == f ? "Stop" : "Play") && g_sound_measuring.empty()) {
            if (playing == f) audio_out::Pause(), playing.clear();
            else audio_out::Load(f), playing = f, started = false;
          }
          ImGui::SameLine();
          const bool clear = ImGui::SmallButton("Clear");
          ImGui::SameLine();
          const std::string name = Utf8(fs::path(f).filename().wstring());
          ImGui::PushTextWrapPos(0);
          if (!x.bad.empty()) ImGui::TextColored(kBad, "%s: %s. It is left out of the mod.", name.c_str(), x.bad.c_str());
          else if (x.seconds < 0) ImGui::TextDisabled("%s  (%d KB, measuring its length...)", name.c_str(), int((x.bytes + 1023) / 1024));
          else if (std::find(kept.begin(), kept.end(), std::pair<int, size_t>{k, i}) == kept.end())
            ImGui::TextColored(kBad, "%s  (%.1f s): with it the mod's sounds are over 24 s together. It is left out of the mod.", name.c_str(), x.seconds);
          else ImGui::TextDisabled("%s  (%.1f s, %d KB)", name.c_str(), x.seconds, int((x.bytes + 1023) / 1024));
          ImGui::PopTextWrapPos();
          ImGui::Unindent(24 * g_scale);
          ImGui::PopID();
          if (clear) {
            if (playing == f) audio_out::Pause(), playing.clear();
            list.erase(list.begin() + ptrdiff_t(i)), Touch();
            break;
          }
        }
        ImGui::PopID();
      }
      double seconds = 0;
      int left_out = 0;
      SoundsKept(&seconds, &left_out);
      ImGui::PushTextWrapPos(0);
      if (left_out) ImGui::TextColored(kBad, "The mod's sounds are over 24 s together: the last %d left out of the mod.", left_out);
      ImGui::TextDisabled("A .wav or .mp3 each, 6 seconds and 2 MB at most, 24 seconds for the whole weapon (now %.1f). The game refuses a longer file, "
                          "it does not cut it. Picking it up, leaning it on the ropes and walking on it always keep the borrowed sound. "
                          "The files go into the mod: use only sounds you may share, your own recordings or sounds whose licence allows it.", seconds);
      ImGui::PopTextWrapPos();
    }
  }
  ImGui::SetNextItemWidth(260 * g_scale);
  if (ImGui::Combo("Can be picked for", &g_w.pool, "Extreme Rules and backstage\0Extreme Rules only\0Backstage only\0")) Touch();
}

void Draw() {
  LoadStock();
  TestRun();
  Heading("Weapons", "A new weapon for Extreme Rules and backstage matches: one of the game's with your pictures, or your own 3D model.");
  ImGui::TextDisabled("Only other looks for the game's own belts and weapons, from another game's disc?");
  ImGui::SameLine();
  if (ImGui::SmallButton("Belt & weapon textures")) GoTo(PageId::kBelts);
  Make();
  // (another page may have used the 3D view since)
  const int frame = ImGui::GetFrameCount();
  if (frame > g_last_frame + 1 && !g_made.pack.empty()) ShowScene(true);
  g_last_frame = frame;
  std::vector<Problem> problems;
  Problems(problems);
  const float w = ImGui::GetContentRegionAvail().x, left = std::max(420 * g_scale, w * 0.42f);
  BeginPane("weapon_body", ImVec2(left, -48 * g_scale), false);
  TextField("Name", g_w.name, sizeof g_w.name);
  TextField("Author (optional)", g_w.author, sizeof g_w.author);
  TextField("Version (optional)", g_w.version, sizeof g_w.version, "1.0");
  if (!g_stock.empty()) {
    DrawModel();
    DrawPictures();
    DrawIcon();
    DrawPose();
    DrawPlay();
  }
  ImGui::Spacing();
  DrawProblems(problems);
  EndPane();
  ImGui::SameLine();
  ImGui::BeginChild("weapon_view", ImVec2(0, -48 * g_scale), false);
  const StockWeapon* acts = Stock(g_w.like);
  if (g_made.bare && acts) {
    if (ImGui::RadioButton("By itself", !g_in_hands)) g_in_hands = false, ShowScene(true);
    ImGui::SameLine();
    if (ImGui::RadioButton("In a superstar's hands", g_in_hands)) g_in_hands = true;
    ImGui::Separator();
  }
  if (g_in_hands && g_made.bare && acts) {
    if (weapon_view::Draw(g_made.bare, *acts, g_w.hold)) Touch();
  } else if (g_made.shown) {
    bool again = ImGui::Checkbox("The game's weapon beside it", &g_show_stock);
    ImGui::SameLine();
    again |= ImGui::Checkbox("What it hits", &g_show_hits);
    ImGui::SameLine();
    const bool reset = ImGui::Button("Reset view");
    if (again || reset) ShowScene(reset);
    const int kb = g_made.rep.kb;
    char text[96];
    std::snprintf(text, sizeof text, "%d of %d KB   %zu triangles", kb, kWeaponMaxKb, g_made.rep.triangles);
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, kb > kWeaponMaxKb ? ImVec4(0.8f, 0.15f, 0.15f, 1)
                                                  : kb > kWeaponWarnKb ? ImVec4(0.75f, 0.5f, 0.1f, 1) : ImVec4(0.2f, 0.6f, 0.35f, 1));
    ImGui::ProgressBar(std::min(1.0f, float(kb) / kWeaponMaxKb), ImVec2(-1, 0), text);
    ImGui::PopStyleColor();
    ImGui::TextUnformatted(kb > kWeaponMaxKb ? "Too big: use fewer triangles or smaller pictures." : kb > kWeaponWarnKb ? "Heavy: few others fit beside it." : "Good size.");
    ImGui::SameLine();
    ImGui::TextDisabled("A match holds %d weapons, %d different ones, %d KB together.", kWeaponsPerMatch, kWeaponKinds, kWeaponMatchKb);
    const ImVec2 room = ImGui::GetContentRegionAvail();
    if (g_made.shown) {
      editor::SetViewHint(false);
      editor::SetObjectView(true);
      editor::DrawView(room.x, std::max(120.0f, room.y - ImGui::GetTextLineHeightWithSpacing()));
      editor::SetViewHint(true);
      editor::SetObjectView(false);
      ImGui::TextDisabled("Right drag: orbit   Middle drag: pan   Wheel: zoom");
    }
  } else if (g_w.base == kFile && g_w.file.empty()) {
    ImGui::TextDisabled("Pick a 3D model to see it here.");
  }
  ImGui::EndChild();
  switch (ModButtons(problems, false)) {
    case 1: SavePack(); break;
    case 2: InstallPack(); break;
  }
}

std::string StateText() {
  return ShapeText() + "|" + g_w.name + "|" + g_w.author + "|" + g_w.version + "|" + std::to_string(g_w.break_hits) + "|" + std::to_string(g_w.sounds) + "|" +
         std::to_string(g_w.pool) + "|" + HoldText() + "|" + PlayText() + "|" + Utf8(g_w.icon) + "|" + std::to_string(g_w.icon_opened.size()) + "|" + g_w.pose + "|" +
         [] { std::string t; for (const auto& l : g_w.sound) { for (const auto& f : l) t += Utf8(f) + ","; t += "|"; } return t; }();
}

void Reset() { g_w = Weapon(), weapon_view::Reset(); }

void WriteProject(ProjectOut& out) {
  static const char* kBases[] = {"stock", "file", "opened"};
  out.Key("name", g_w.name);
  out.Key("author", g_w.author);
  out.Key("version", g_w.version);
  out.Key("like", g_w.like);
  out.Key("model", kBases[g_w.base]);
  out.Key("stock", g_w.stock);
  if (g_w.base == kFile) out.File("file", g_w.file, "weapon/model");
  if (g_w.base == kOpened && !out.keys_only) out.files.push_back({"weapon/opened.pac", g_w.opened});
  out.Key("opened_stock", int(g_w.opened_stock));
  out.Key("fit", int(g_w.fit));
  out.Key("obj_unit", g_w.obj_unit);
  char b[160];
  std::snprintf(b, sizeof b, "%g %g %g %g %g %g %g", g_w.size, g_w.turn[0], g_w.turn[1], g_w.turn[2], g_w.move[0], g_w.move[1], g_w.move[2]);
  out.Key("shape", b);
  if (g_w.hold.Any()) out.Key("hold", HoldText());
  out.Key("picture_max", g_w.picture_max);
  out.Key("break_hits", g_w.break_hits);
  out.Key("sounds", g_w.sounds);
  out.Key("pool", g_w.pool);
  if (g_w.damage >= 0 || g_w.weight >= 0 || g_w.own_hits) out.Key("play", PlayText());
  if (!g_w.pose.empty()) out.Key("pose", g_w.pose);
  if (!g_w.icon.empty()) out.File("icon", g_w.icon, "weapon/icon");
  else if (!g_w.icon_opened.empty() && !out.keys_only) out.files.push_back({"weapon/icon_opened.png", g_w.icon_opened});
  for (int k = 0; k < kSoundEvents; ++k)  // (project keys own_sound_hit_1 ..: not the manifest's)
    for (size_t i = 0; i < g_w.sound[k].size() && i < ws::kMostFiles; ++i) {
      const std::string n = std::string(kSounds[k].key) + "_" + std::to_string(i + 1);
      out.File("own_" + n, g_w.sound[k][i], "weapon/" + n);
    }
  int i = 0;
  for (const auto& [k, v] : g_w.pictures) {
    out.Key("picture_name" + std::to_string(i), k);
    out.File("picture" + std::to_string(i), v, "weapon/picture" + std::to_string(i));
    ++i;
  }
  if (g_w.base != kFile || out.keys_only) return;
  // (the 3D file's own pictures, beside the project's copy of it: found there by their names)
  for (size_t k = 0; k < g_made.rep.files.size(); ++k)
    out.File("model_picture" + std::to_string(k), Wide(g_made.rep.files[k]), "weapon/" + Utf8(fs::u8path(g_made.rep.files[k]).stem().wstring()));
}

bool ReadProject(const ProjectIn& in) {
  Weapon w;
  std::snprintf(w.name, sizeof w.name, "%s", in.Get("name").c_str());
  std::snprintf(w.author, sizeof w.author, "%s", in.Get("author").c_str());
  std::snprintf(w.version, sizeof w.version, "%s", in.Get("version").c_str());
  w.like = in.GetInt("like", 4), w.stock = in.GetInt("stock", 4);
  const std::string model = in.Get("model");
  w.base = model == "file" ? kFile : model == "opened" ? kOpened : kStock;
  if (!in.Get("file").empty()) w.file = in.Extract(in.Get("file"));
  if (const ZipEntry* e = in.Find("weapon/opened.pac")) w.opened = e->data;
  w.pose = PoseText(PoseFromText(in.Get("pose")));
  if (!in.Get("icon").empty()) w.icon = in.Extract(in.Get("icon"));
  for (int k = 0; k < kSoundEvents; ++k)
    for (size_t i = 0; i < ws::kMostFiles; ++i)
      if (const std::string f = in.Get(("own_" + std::string(kSounds[k].key) + "_" + std::to_string(i + 1)).c_str()); !f.empty())
        if (const std::wstring path = in.Extract(f); !path.empty()) w.sound[k].push_back(path);
  if (const ZipEntry* e = in.Find("weapon/icon_opened.png")) w.icon_opened = e->data;
  w.opened_stock = in.GetInt("opened_stock", 0) != 0;
  w.fit = in.GetInt("fit", 1) != 0, w.obj_unit = in.GetInt("obj_unit", 0);
  std::sscanf(in.Get("shape").c_str(), "%f %f %f %f %f %f %f", &w.size, &w.turn[0], &w.turn[1], &w.turn[2], &w.move[0], &w.move[1], &w.move[2]);
  std::sscanf(in.Get("hold").c_str(), "%f %f %f %f %f %f", &w.hold.turn[0], &w.hold.turn[1], &w.hold.turn[2], &w.hold.move[0], &w.hold.move[1], &w.hold.move[2]);
  weapon_view::Reset();
  w.picture_max = in.GetInt("picture_max", 0);
  w.break_hits = in.GetInt("break_hits", -1), w.sounds = in.GetInt("sounds", 0), w.pool = in.GetInt("pool", 0);
  if (const std::string play = in.Get("play"); !play.empty()) {  // (PlayText: damage|weight|own hits|x y z r|...)
    int own = 0;
    std::sscanf(play.c_str(), "%f|%d|%d", &w.damage, &w.weight, &own);
    w.own_hits = own != 0;
    size_t at = 0;
    for (int bar = 0; bar < 3 && at != std::string::npos; ++bar) at = play.find('|', at ? at + 1 : 0);
    while (at != std::string::npos && w.hits.size() < 5) {
      std::array<float, 4> h{};
      if (std::sscanf(play.c_str() + at + 1, "%f %f %f %f", &h[0], &h[1], &h[2], &h[3]) == 4) w.hits.push_back(h);
      at = play.find('|', at + 1);
    }
  }
  for (int i = 0; i < 99; ++i) {
    const std::string n = std::to_string(i), k = in.Get(("picture_name" + n).c_str()), f = in.Get(("picture" + n).c_str());
    if (k.empty()) break;
    if (!f.empty()) w.pictures[k] = in.Extract(f);
  }
  for (int i = 0; i < 99; ++i) {
    const std::string f = in.Get(("model_picture" + std::to_string(i)).c_str());
    if (f.empty()) break;
    in.Extract(f);
  }
  g_w = std::move(w);
  return true;
}

// (a finished weapon: its model as it is, with new pictures and settings)
bool ReadMod(const ProjectIn& in) {
  const ZipEntry* e = in.Find("weapon.pac");
  if (!e) return false;
  Weapon w;
  std::snprintf(w.name, sizeof w.name, "%s", in.Get("name").c_str());
  std::snprintf(w.author, sizeof w.author, "%s", in.Get("author").c_str());
  std::snprintf(w.version, sizeof w.version, "%s", in.Get("version").c_str());
  w.like = in.GetInt("like", 4);
  w.base = kOpened, w.opened = e->data, w.opened_stock = in.Get("source") == "stock";
  if (const ZipEntry* icon = in.Find("icon.png"); icon && icon->data.size() <= kIconMostBytes) w.icon_opened = icon->data;
  for (int k = 0; k < kSoundEvents; ++k)  // (a finished mod's own sounds: written out beside the project's files, kept as they are)
    for (const auto& f : ws::Names(in.Get(kSounds[k].key)))
      if (w.sound[k].size() < ws::kMostFiles && !ws::BadName(f) && in.Find(f)) w.sound[k].push_back(in.Extract(f));
  w.pose = PoseText(PoseFromText(in.Get("pose")));
  w.break_hits = in.GetInt("break_hits", -1), w.sounds = in.GetInt("sounds", 0);
  if (!in.Get("damage").empty()) w.damage = float(std::atof(in.Get("damage").c_str()));
  w.weight = std::clamp(in.GetInt("weight", -1), -1, 2);
  for (int i = 1; i <= 5; ++i) {
    std::array<float, 4> h{};
    if (std::sscanf(in.Get(("hit" + std::to_string(i)).c_str()).c_str(), "%f %f %f %f", &h[0], &h[1], &h[2], &h[3]) == 4) w.own_hits = true, w.hits.push_back(h);
  }
  const std::string pool = in.Get("pool");
  const bool ext = pool.find("extreme") != std::string::npos, back = pool.find("backstage") != std::string::npos;
  w.pool = ext == back ? 0 : ext ? 1 : 2;
  weapon_view::Reset();
  g_w = std::move(w);
  return true;
}

}  // namespace

void TestStart(const std::wstring& spec, const std::wstring& save) {
  g_test_spec = spec;
  g_test_save = save;
}

PageHooks hooks = {"weapon", Draw, Problems, Reset, StateText, WriteProject, ReadProject, ReadMod};

void LinkInit() { blender_link::On("weapon.return", TakeFromBlender); }
void LinkTest(int like) {  // (test aid: Template to Blender for that weapon)
  LoadStock();
  g_w.like = like, g_w.base = kFile;
  std::snprintf(g_w.name, sizeof g_w.name, "Link Test");
  TemplateToBlender();
}

}  // namespace weapon_page
}  // namespace mm
