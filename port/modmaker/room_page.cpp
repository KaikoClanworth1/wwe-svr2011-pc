// The Room Maker: a backstage of one's own - a room, or several one walks between - drawn on a floor plan
// (svrfmt/room_build.h builds it; the game side is src/hctp). Installs into <game>\Mods\Backstage\<id>.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <set>

#include "app.h"
#include "imgui.h"
#include "room_import.h"
#include "room_preview.h"
#include "room_view.h"
#include "svrfmt/room_build.h"
#include "svrfmt/png.h"
#include "svrfmt/room_fx.h"
#include "svrfmt/weapon.h"

namespace mm {
namespace room_page {

using namespace svrfmt;
using namespace room_view;

namespace {

RoomWorld g_w;
int g_room = 0;                    // the room shown
int g_pick = kNothing, g_index = -1;
bool g_view3d = true;
std::vector<std::string> g_mine;   // one's own 3D files (the palette's last tab)
std::vector<RoomWorld> g_undo, g_redo;
RoomWorld g_last;                  // (as it was at the last step)
std::string g_last_state;

// The last build: for the 3D view, Save and Install.
struct Built {
  std::string state;
  std::map<std::string, Bytes> files;
  RoomReport rep;
  bool ok = false;
};
Built g_built;
bool g_building = false;           // (a build whose result is not taken in yet)

std::vector<StockWeapon> g_stock;
std::wstring g_stock_for;
std::wstring g_test_spec, g_test_save;

const COMDLG_FILTERSPEC kModel[1] = {{L"3D model (FBX, OBJ, Blender, glTF, STL, PLY, USD, 2K .mdl)", L"*.mdl;*.fbx;*.obj;*.blend;*.glb;*.gltf;*.stl;*.ply;*.usd;*.usda;*.usdc;*.usdz;*.abc"}};
const COMDLG_FILTERSPEC kBroken[1] = {{L"3D model (*.fbx; *.obj)", L"*.fbx;*.obj"}};
const COMDLG_FILTERSPEC kLoop[1] = {{L"Sound (*.mp3; *.wav)", L"*.mp3;*.wav"}};
const COMDLG_FILTERSPEC kSong[1] = {{L"Song (*.mp3)", L"*.mp3"}};
const char* kWallText[] = {"back wall", "right wall", "camera side", "left wall"};

bool Text(const char* label, std::string& s, const char* hint = nullptr, float width = 220) {
  char b[128];
  std::snprintf(b, sizeof b, "%s", s.c_str());
  if (!TextField(label, b, sizeof b, hint, width)) return false;
  s = b;
  return true;
}

std::string ModId() { return IdFrom(g_w.id.empty() ? g_w.name : g_w.id, "my_backstage"); }

std::string StateText() { return RoomsToText(g_w); }

// ... and when its files were last changed: a model saved again in Blender is built again.
std::string BuildState() {
  std::string t = StateText();
  std::set<std::string> files;
  for (const auto& r : g_w.rooms) {
    files.insert(r.floor), files.insert(r.walls), files.insert(r.model), files.insert(r.solid);
    for (const auto& o : r.objects) files.insert(o.file), files.insert(o.picture), files.insert(o.broken), files.insert(o.sound);
    for (const auto& o : r.effects) files.insert(o.picture);
  }
  for (const auto& f : files) {
    if (f.find_first_of("/\\") == std::string::npos) continue;
    std::error_code ec;
    const auto when = fs::last_write_time(fs::u8path(f), ec);
    if (!ec) t += std::to_string(int64_t(when.time_since_epoch().count())) + "\n";
  }
  return t;
}

const char* kIn = "It was in the way of ";
// The things just put in whose model has only now been read (scale 0: one's own file, still without a size; -1: one of ours).
void FinishNew() {
  for (int k = 0; k < int(g_w.rooms.size()); ++k) {
    auto& all = g_w.rooms[size_t(k)].objects;
    for (size_t i = 0; i < all.size(); ++i) {
      RoomObject& o = all[i];
      if (o.scale > 0) continue;
      std::string err;
      const RoomModel* m = ModelOf(o.file, o.tip, o.picture, &err);
      if (!m && err.empty()) continue;
      if (!m) {
        Status(err);
        std::erase(g_mine, o.file);
        all.erase(all.begin() + long(i--)), g_pick = kNothing, Touch();
        continue;
      }
      if (o.scale < 0) {
        o.scale = 1;
      } else {
        o.scale = SensibleScale(*m);
        if (!m->notes.empty()) Status(m->notes[0]);
        else if (o.scale != 1) Status("Its size was " + std::string(o.scale < 1 ? "far too big" : "far too small") + " for a room, so it was made to fit. Change it with Size.");
      }
      Settle(g_w.rooms[size_t(k)], o, true);
      if (const std::string why = InTheWay(g_w, k, o); !why.empty()) Status(MoveOutOfTheWay(g_w, k, o) ? kIn + why + ", so it was moved next to it." : "There is no free place for it: it is in the way of " + why + ".");
      Touch();
    }
  }
}
bool Pending() {
  for (const auto& r : g_w.rooms)
    for (const auto& o : r.objects)
      if (o.scale <= 0) return true;
  return false;
}

void AddObject(const std::string& what, float x, float z, const std::string& picture = "") {
  RoomObject o;
  o.file = what, o.x = x, o.z = z, o.scale = 0, o.picture = picture;
  if (const RoomThing* t = RoomThingOf(what)) o.turn = t->turn, o.y = t->up, o.scale = -1;
  else if (std::find(g_mine.begin(), g_mine.end(), what) == g_mine.end()) g_mine.push_back(what);
  if (what == "builtin:poster" || what == "builtin:carpet") o.hit = "none";
  auto& all = g_w.rooms[size_t(g_room)].objects;
  all.push_back(o), g_pick = kObject, g_index = int(all.size()) - 1;
  Touch();
}

// One's own 3D file: as it is, or through Blender first. `then` gets the file to use.
void Import(const std::wstring& file, std::function<void(const std::string&)> then) {
  const auto done = [then](std::wstring f, std::string why) {
    if (f.empty()) Status(why);
    else then(Utf8(f));
  };
  if (Lower(PathStr(fs::path(file).extension())) == ".mdl") newer_page::ConvertRaw(file, done);  // (a raw model of a newer 2K game)
  else if (NeedsBlender(file)) ConvertWithBlender(file, done);
  else then(Utf8(file));
}
void ImportObject(const std::wstring& file) {
  Import(file, [room = g_room](const std::string& f) {
    if (room >= int(g_w.rooms.size())) return;
    g_room = room;
    AddObject(f, 0, g_w.rooms[size_t(room)].depth / 4);
    Status(FileName(Wide(f)) + " is in the room. Drag it where you want it.");
  });
}

std::vector<std::wstring> g_incoming;  // (AddFile: from another page)

void ForgetSteps() { g_undo.clear(), g_redo.clear(), g_last = RoomWorld(), g_last_state.clear(); }
// Each frame: what changed since the last step is a step of its own once the mouse lets go.
void KeepStep() {
  if (ImGui::IsAnyItemActive() || ImGui::IsMouseDown(0) || Pending()) return;
  const std::string now = StateText();
  if (now == g_last_state) return;
  if (!g_last.rooms.empty()) {
    g_undo.push_back(g_last), g_redo.clear();
    if (g_undo.size() > 100) g_undo.erase(g_undo.begin());
  }
  g_last = g_w, g_last_state = now;
}
void Step(std::vector<RoomWorld>& from, std::vector<RoomWorld>& to) {
  if (from.empty()) return;
  to.push_back(g_w);
  g_w = from.back(), from.pop_back();
  g_last = g_w, g_last_state = StateText();
  g_room = std::clamp(g_room, 0, std::max(0, int(g_w.rooms.size()) - 1)), g_pick = kNothing;
  Touch();
}

bool DeletePicked() {
  if (g_room >= int(g_w.rooms.size()) || g_index < 0) return false;
  RoomSpec& r = g_w.rooms[size_t(g_room)];
  const auto drop = [&](auto& all, int i) { return i < int(all.size()) ? all.erase(all.begin() + i), true : false; };
  const bool ok = g_pick == kObject ? drop(r.objects, g_index) : g_pick == kWeapon ? drop(r.weapons, g_index) : g_pick == kEffect ? drop(r.effects, g_index)
                  : g_pick == kDoorEnd ? drop(g_w.doors, g_index / 2) : false;
  g_pick = kNothing;
  if (ok) Touch();
  return ok;
}
void CopyPicked() {
  RoomSpec& r = g_w.rooms[size_t(g_room)];
  const auto twin = [&](auto& all) {
    if (g_index < 0 || g_index >= int(all.size())) return;
    auto c = all[size_t(g_index)];
    c.x += c.x + 1.5f < r.width / 2 - 1 ? 1.5f : -1.5f;
    all.push_back(c), g_index = int(all.size()) - 1, Touch();
  };
  if (g_pick == kObject) {
    twin(r.objects);
    if (g_index >= 0 && g_index < int(r.objects.size())) Settle(r, r.objects[size_t(g_index)], false), MoveOutOfTheWay(g_w, g_room, r.objects[size_t(g_index)]);
  } else if (g_pick == kWeapon) twin(r.weapons);
  else if (g_pick == kEffect) twin(r.effects);
}

// (the encoder writes a file: through a temp one)
Bytes PngBytes(const Image& img) {
  std::error_code ec;
  const fs::path tmp = fs::temp_directory_path(ec) / (L"svr2011_mm_room" + std::to_wstring(GetCurrentProcessId()) + L".png");
  Bytes out;
  if (SavePng(PathStr(tmp), img)) ReadFile(PathStr(tmp), out);
  fs::remove(tmp, ec);
  return out;
}

std::string WeaponName(const std::string& w) {
  for (const auto& s : g_stock)
    if (std::to_string(s.id) == w) return s.name;
  return w.empty() ? "(pick one)" : w;
}

void LoadStock() {
  if (g_stock_for == g_game) return;
  g_stock_for = g_game;
  g_stock.clear();
  g_built = Built();
  std::string err;
  if (!g_game.empty() && !StockWeapons(PathStr(fs::path(g_game) / L"pac" / L"bg" / L"bgEtc.pac"), g_stock, &err)) Log("rooms: weapons: " + err);
}

float HalfOf(const RoomSpec& r, Wall w) { return (w == Wall::kBack || w == Wall::kFront ? r.width : r.depth) / 2; }

// Keeps everything of a room inside it (after its size changed).
void Tidy(int room) {
  RoomSpec& r = g_w.rooms[size_t(room)];
  const float hx = r.width / 2 - 1, hz = r.depth / 2 - 1;
  for (auto& o : r.objects) Settle(r, o, false);
  for (auto& o : r.weapons) o.x = std::clamp(o.x, -hx, hx), o.z = std::clamp(o.z, -hz, hz);
  for (auto& o : r.effects) o.x = std::clamp(o.x, -hx, hx), o.z = std::clamp(o.z, -hz, hz);
  for (auto& d : g_w.doors)
    for (DoorEnd* e : {&d.a, &d.b})
      if (e->room == room) e->along = std::clamp(e->along, -HalfOf(r, e->wall) + 1.5f, HalfOf(r, e->wall) - 1.5f);
}

// A place on that wall 3 m from every other door, the nearest to `want`; false: the wall is full.
bool FreePlace(int room, Wall wall, float want, float& along) {
  const float most = HalfOf(g_w.rooms[size_t(room)], wall) - 1.5f;
  for (float off = 0; off <= 2 * most + 1; off += 0.5f)
    for (float at : {want + off, want - off}) {
      if (std::fabs(at) > most) continue;
      bool ok = true;
      for (const auto& d : g_w.doors)
        for (const DoorEnd* e : {&d.a, &d.b}) ok &= !(e->room == room && e->wall == wall && std::fabs(e->along - at) < 3);
      if (ok) return along = at, true;
    }
  return false;
}

// Both ends at once. The way in is on the wall across from the way out (else on any free one).
bool AddDoor(int from, Wall wall, float want, int to) {
  RoomDoor d;
  d.a.room = from, d.b.room = to;
  bool ok = false;
  for (int k = 0; k < 4 && !ok; ++k) ok = FreePlace(from, d.a.wall = Wall((int(wall) + k) % 4), k ? 0 : want, d.a.along);
  static const Wall kAcross[] = {Wall::kFront, Wall::kLeft, Wall::kBack, Wall::kRight};
  const Wall tries[] = {kAcross[int(wall)], Wall::kBack, Wall::kLeft, Wall::kRight, Wall::kFront};
  bool in = false;
  for (int k = 0; k < 5 && !in; ++k) in = FreePlace(to, d.b.wall = tries[k], 0, d.b.along);
  if (!ok || !in) return Status("There is no free wall for another door."), false;
  g_w.doors.push_back(d);
  Touch();
  return true;
}

int AddRoom() {
  RoomSpec r;
  r.name = "Room " + std::to_string(g_w.rooms.size() + 1);
  g_w.rooms.push_back(r);
  Touch();
  return int(g_w.rooms.size()) - 1;
}

void DeleteRoom(int k) {
  g_w.rooms.erase(g_w.rooms.begin() + k);
  std::erase_if(g_w.doors, [&](const RoomDoor& d) { return d.a.room == k || d.b.room == k; });
  for (auto& d : g_w.doors)
    for (DoorEnd* e : {&d.a, &d.b}) e->room -= e->room > k;
  g_room = std::clamp(g_room, 0, std::max(0, int(g_w.rooms.size()) - 1));
  g_pick = kNothing;
  Touch();
}

// Joins a room nobody can reach to the first one.
void JoinRooms() {
  for (size_t guard = 0; guard < g_w.rooms.size(); ++guard) {
    std::vector<bool> in(g_w.rooms.size());
    in[0] = true;
    for (size_t pass = 0; pass < g_w.rooms.size(); ++pass)
      for (const auto& d : g_w.doors)
        if (in[size_t(d.a.room)] || in[size_t(d.b.room)]) in[size_t(d.a.room)] = in[size_t(d.b.room)] = true;
    const auto lone = std::find(in.begin(), in.end(), false);
    if (lone == in.end()) return;
    if (!AddDoor(0, Wall::kRight, 0, int(lone - in.begin()))) return;
  }
}

void Problems(std::vector<Problem>& p) {
  if (g_game.empty()) p.push_back(Error("Pick your game folder first."));
  if (g_w.rooms.empty()) return;
  if (g_w.name.empty()) p.push_back(Error("Give your backstage a name."));
  RoomReport rep;
  CheckRooms(g_w, rep);
  for (const auto& e : rep.errors) {
    if (e.find("must be above 0") != std::string::npos && Pending()) continue;  // (just put in, still being read)
    if (e.find("has no door leading to it") != std::string::npos) p.push_back(Error(e).With("Add a door to it", JoinRooms, "a door joins it to the first room"));
    else p.push_back(Error(e));
  }
  for (const auto& e : rep.warnings) p.push_back(Warning(e));
  for (int k = 0; k < int(g_w.rooms.size()); ++k)
    for (int i = 0; i < int(g_w.rooms[size_t(k)].objects.size()); ++i) {
      const RoomObject& o = g_w.rooms[size_t(k)].objects[size_t(i)];
      if (o.scale <= 0) continue;
      const std::string who = g_w.rooms[size_t(k)].name + ": " + RoomThingName(o.file);
      const auto show = [k, i] { g_room = k, g_pick = kObject, g_index = i; };
      std::string err;
      const RoomModel* m = ModelOf(o.file, o.tip, o.picture, &err);
      if (!m && !err.empty()) p.push_back(Error(who + ": " + err + ".").With("Delete it", [show] { show(), DeletePicked(); }));
      if (!m) continue;
      if (const std::string why = InTheWay(g_w, k, o); !why.empty())
        p.push_back(Error(who + " is in the way of " + why + ".").With("Move it for me", [k, i, show] {
          show();
          if (!MoveOutOfTheWay(g_w, k, g_w.rooms[size_t(k)].objects[size_t(i)])) Status("There is no free place for it in this room. Make the room bigger, or delete it.");
          Touch();
        }, "it was moved to the nearest free place").With("Show me", show));
      if (m->Triangles() > 40000)
        p.push_back(Warning(who + " is very detailed (" + std::to_string(m->Triangles()) + " triangles). The room may not fit, or run slowly. In Blender, the Decimate modifier makes it simpler.").With("Show me", show));
    }
  if (g_built.state != BuildState()) return;
  for (const auto& e : g_built.rep.errors) p.push_back(Error(e));
  for (const auto& e : g_built.rep.warnings) {
    if (std::find(rep.warnings.begin(), rep.warnings.end(), e) != rep.warnings.end()) continue;
    // (a room whose model reaches below height 0: the fix raises the whole room so that its lowest floor lies at 0)
    const auto low = std::find_if(g_built.rep.low_floors.begin(), g_built.rep.low_floors.end(), [&](const std::pair<int, float>& l) {
      return l.first >= 0 && l.first < int(g_w.rooms.size()) && e.rfind(g_w.rooms[size_t(l.first)].name + ": the room's model goes", 0) == 0;
    });
    if (low == g_built.rep.low_floors.end()) { p.push_back(Warning(e)); continue; }
    p.push_back(Warning(e).With("Raise the room for me", [room = low->first, by = low->second] {
      if (room < int(g_w.rooms.size())) g_w.rooms[size_t(room)].model_lift += by, Touch();
    }, "the room was raised: its lowest floor is at height 0 now"));
  }
}

// Builds the rooms on a worker, then `then` on the UI thread (only when they were built).
void Build(std::function<void()> then) {
  if (Busy() || g_building || g_game.empty() || g_w.rooms.empty()) return;
  const std::string state = BuildState();
  if (g_built.state == state) {
    if (g_built.ok && then) then();
    return;
  }
  std::vector<std::string> taken;  // (the codes of the other installed backstage mods, their areas' too)
  {
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(fs::path(g_game) / L"Mods" / L"Backstage", ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
      if (it.depth() == 0 && it->path().filename() == Wide(ModId())) it.disable_recursion_pending();
      if (it.depth() > 3) it.disable_recursion_pending();
      Bytes t;
      if (it->path().filename() != L"manifest.txt" || !svrfmt::ReadFile(PathStr(it->path()), t)) continue;
      const std::string text = "\n" + std::string(t.begin(), t.end());
      if (const size_t at = text.rfind("\ngimmick="); at != std::string::npos) taken.push_back(text.substr(at + 9, 4));
    }
  }
  auto b = std::make_shared<Built>();
  b->state = state;
  g_building = true;
  RunInBackground([b, taken, w = g_w, id = ModId(), pac = PathStr(fs::path(g_game) / L"pac"), then]() mutable {
    Progress("Building the rooms");
    w.id = id, w.taken = taken;
    b->ok = BuildRooms(w, pac, b->files, b->rep);
    if (b->ok) {
      // (made by, and what the page needs to open the mod again: sounds and songs come from the mod itself)
      const std::string by = MadeWith();
      Bytes& m = b->files["manifest.txt"];
      m.insert(m.end(), by.begin(), by.end());
      for (size_t k = 0; k < w.rooms.size(); ++k)
        for (size_t n = 0; n < w.rooms[k].sounds.size(); ++n) {
          const std::string at = "audio/room" + std::to_string(k + 1) + "_" + std::to_string(n + 1) + ".";
          for (const auto& [f, d] : b->files)
            if (f.rfind(at, 0) == 0) w.rooms[k].sounds[n].file = f;
        }
      for (size_t k = 0; k < w.rooms.size(); ++k)
        for (size_t n = 0; n < w.rooms[k].objects.size(); ++n) {
          auto& o = w.rooms[k].objects[n];
          const std::string at = "audio/thing" + std::to_string(k + 1) + "_" + std::to_string(n + 1) + ".";
          if (o.does.empty()) o.sound.clear(), o.broken.clear();
          for (const auto& [f, d] : b->files)
            if (f.rfind(at, 0) == 0) o.sound = f;
        }
      for (size_t n = 0; n < w.music.size(); ++n) {
        char f[32];
        std::snprintf(f, sizeof f, "music/bgm%02d.mp3", int(n));
        w.music[n] = f;
      }
      // (own pictures go along as new PNGs and own 3D models as plain OBJs, so the mod opens again; the files themselves
      // stay here: they can hold folder names)
      std::map<std::string, std::string> models;
      const auto model = [&](std::string& f, int tip, const std::string& picture, bool whole_room) {
        if (f.find_first_of("/\\") == std::string::npos) return false;
        const std::string key = f + "|" + std::to_string(tip) + "|" + picture + (whole_room ? "|room" : "");
        if (const auto it = models.find(key); it != models.end()) return f = it->second, true;
        RoomModel m;
        std::string err, mtl;
        if (!LoadRoomModel(f, pac, tip, picture, m, &err)) return false;
        const std::string name = "model" + std::to_string(models.size() + 1), obj = RoomModelObj(m, name, whole_room, mtl);
        for (size_t q = 0; q < m.pictures.size(); ++q) {
          Image im;
          if (DdsDecode(m.pictures[q].data, im)) b->files["rooms/" + name + "_" + std::to_string(q) + ".png"] = PngBytes(im);
        }
        b->files["rooms/" + name + ".obj"] = Bytes(obj.begin(), obj.end());
        b->files["rooms/" + name + ".mtl"] = Bytes(mtl.begin(), mtl.end());
        models[key] = "rooms/" + name + ".obj";
        return f = models[key], true;
      };
      for (auto& r : w.rooms) {
        model(r.model, 0, "", true);
        for (auto& o : r.objects)
          if (o.file.rfind("builtin:", 0) && o.file.rfind("game:", 0) && model(o.file, o.tip, o.picture, false)) o.tip = 0, o.picture.clear();
        for (auto& o : r.objects)
          if (o.broken.rfind("builtin:", 0) && o.broken.rfind("game:", 0)) model(o.broken, 0, "", false);
      }
      std::map<std::string, std::string> pics;
      const auto keep = [&](std::string& f) {
        if (f.find_first_of("/\\") == std::string::npos) return;
        if (const auto it = pics.find(f); it != pics.end()) return void(f = it->second);
        Image im;
        if (!LoadImageFile(f, im)) return;
        if (const int big = std::max(im.w, im.h); big > 1024)
          im = Resize(im, std::max(1, im.w * 1024 / big), std::max(1, im.h * 1024 / big));
        const std::string name = "rooms/picture" + std::to_string(pics.size() + 1) + ".png";
        Bytes png = PngBytes(im);
        if (png.empty()) return;
        b->files[name] = std::move(png);
        pics[f] = name;
        f = name;
      };
      for (auto& r : w.rooms) {
        keep(r.floor), keep(r.walls);
        for (auto& o : r.objects) keep(o.picture);
        for (auto& o : r.effects) keep(o.picture);
      }
      for (auto& r : w.rooms) {  // (no folder of the author's goes out with the mod)
        const auto bare = [](std::string& f) { if (f.rfind("rooms/", 0) != 0 && f.find_first_of("/\\") != std::string::npos) f = FileName(Wide(f)); };
        bare(r.floor), bare(r.walls), bare(r.model), bare(r.solid);
        for (auto& o : r.objects) bare(o.file), bare(o.picture), bare(o.broken);
        for (auto& o : r.effects) bare(o.picture);
      }
      const std::string t = RoomsToText(w);
      b->files["rooms.txt"] = Bytes(t.begin(), t.end());
    }
    OnUiThread([b, then] {
      g_building = false;
      g_built = std::move(*b);
      for (const auto& e : g_built.rep.errors) Log("rooms: " + e);
      for (const auto& e : g_built.rep.notes) Log("rooms: " + e);
      if (g_built.ok && then) then();
      else if (!g_built.ok) Status("The rooms can't be built yet: see the list on the page.");
    });
  });
}

std::vector<ZipEntry> Files() {
  std::vector<ZipEntry> z;
  for (const auto& [n, d] : g_built.files) z.push_back({n, d});
  return z;
}

void SavePack() {
  const std::wstring f = PickFile(true, L"Save the backstage", kModFilter, 1, L"svrmod", (Wide(ModId()) + L".svrmod").c_str());
  if (f.empty()) return;
  Build([f] {
    if (WriteFile(Utf8(f), ZipWrite(Files()))) Status("Saved " + Utf8(f) + " (add it in the launcher's Mods tab with +).");
    else Status("The backstage could not be written.");
  });
}

void InstallPack() {
  Build([] {
    const fs::path dir = fs::path(g_game) / L"Mods" / L"Backstage" / fs::u8path(ModId());
    std::string why;
    if (!InstallModFiles(dir, Files(), &why)) Status("Not installed: " + why);
    else Status("Installed: " + PathStr(dir));
  });
}

// ---- the floor plan

struct Plan {
  ImVec2 mid;
  float k;  // pixels a metre
  ImVec2 At(float x, float z) const { return {mid.x + x * k, mid.y - z * k}; }
};
ImVec2 DoorAt(const RoomSpec& r, const DoorEnd& e, const Plan& p) {
  switch (e.wall) {
    case Wall::kBack: return p.At(e.along, r.depth / 2);
    case Wall::kRight: return p.At(r.width / 2, -e.along);
    case Wall::kFront: return p.At(-e.along, -r.depth / 2);
    default: return p.At(-r.width / 2, e.along);
  }
}
// The wall nearest to a place in the room, and where along it
Wall NearWall(const RoomSpec& r, float x, float z, float* along, float* off) {
  const float d[4] = {std::fabs(r.depth / 2 - z), std::fabs(r.width / 2 - x), std::fabs(r.depth / 2 + z), std::fabs(r.width / 2 + x)};
  const int w = int(std::min_element(d, d + 4) - d);
  *off = d[w];
  *along = w == 0 ? x : w == 1 ? -z : w == 2 ? -x : z;
  return Wall(w);
}

Event DrawPlan(float w, float h) {
  Event ev;
  RoomSpec& r = g_w.rooms[size_t(g_room)];
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 at = ImGui::GetCursorScreenPos();
  ImGui::InvisibleButton("plan", ImVec2(w, h));
  std::string payload;
  if (ImGui::BeginDragDropTarget()) {
    if (const ImGuiPayload* d = ImGui::AcceptDragDropPayload(kPayload)) payload.assign(static_cast<const char*>(d->Data), size_t(d->DataSize));
    ImGui::EndDragDropTarget();
  }
  const bool hot = ImGui::IsItemHovered();
  const ImVec2 mouse = ImGui::GetIO().MousePos;
  const float s = g_scale;
  dl->AddRectFilled(at, {at.x + w, at.y + h}, IM_COL32(24, 25, 29, 255), 6 * s);
  Plan p;
  p.k = std::max(1.0f, std::min((w - 110 * s) / r.width, (h - 110 * s) / r.depth));
  p.mid = {at.x + w / 2, at.y + h / 2 - 8 * s};
  const ImVec2 a = p.At(-r.width / 2, r.depth / 2), b = p.At(r.width / 2, -r.depth / 2);
  dl->AddRectFilled(a, b, IM_COL32(58, 60, 66, 255));
  for (float x = std::ceil(-r.width / 2); x < r.width / 2; x += 1) dl->AddLine(p.At(x, r.depth / 2), p.At(x, -r.depth / 2), IM_COL32(255, 255, 255, int(x) % 5 ? 10 : 24));
  for (float z = std::ceil(-r.depth / 2); z < r.depth / 2; z += 1) dl->AddLine(p.At(-r.width / 2, z), p.At(r.width / 2, z), IM_COL32(255, 255, 255, int(z) % 5 ? 10 : 24));
  dl->AddRect(a, b, IM_COL32(200, 200, 205, 255), 0, 0, 3 * s);
  dl->AddLine({a.x, b.y}, b, IM_COL32(120, 122, 130, 255), 5 * s);
  const char* cam = "camera side";
  dl->AddText({p.mid.x - ImGui::CalcTextSize(cam).x / 2, b.y + 26 * s}, IM_COL32(150, 152, 160, 255), cam);
  if (g_room == 0)  // (where a one on one starts)
    for (float x : {-1.2f, 1.2f}) {
      dl->AddCircleFilled(p.At(x, 0), 0.35f * p.k + 2, IM_COL32(60, 150, 90, 150));
      dl->AddText(p.At(x - 0.3f, -0.5f), IM_COL32(140, 220, 160, 200), "start");
    }
  static int drag = kNothing, drag_index = -1;
  static ImVec2 grab;
  int over = kNothing, over_index = -1;
  const auto near_to = [&](ImVec2 q, float reach) { return std::hypot(mouse.x - q.x, mouse.y - q.y) < reach; };
  const auto label = [&](ImVec2 q, const std::string& t, ImU32 c) { dl->AddText({q.x - ImGui::CalcTextSize(t.c_str()).x / 2, q.y}, c, t.c_str()); };
  for (int i = 0; i < int(r.objects.size()); ++i) {
    const auto& o = r.objects[size_t(i)];
    const ImVec2 q = p.At(o.x, o.z);
    const bool on = g_pick == kObject && g_index == i;
    const float t = o.turn * 0.0174533f;
    float z = 9 * s;
    ImVec2 c[4] = {{q.x - z, q.y - z}, {q.x + z, q.y - z}, {q.x + z, q.y + z}, {q.x - z, q.y + z}};
    if (const RoomModel* m = ModelOf(o.file, o.tip, o.picture); m && o.scale > 0) {  // (as big as it is)
      const float hx = std::max(0.12f, (m->hi[0] - m->lo[0]) / 20 * o.scale * o.stretch[0]), hz = std::max(0.12f, (m->hi[2] - m->lo[2]) / 20 * o.scale * o.stretch[2]);
      const float fx = std::sin(t), fz = -std::cos(t);
      const float sign[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
      for (int k = 0; k < 4; ++k) c[k] = p.At(o.x - fz * hx * sign[k][0] + fx * hz * sign[k][1], o.z + fx * hx * sign[k][0] + fz * hz * sign[k][1]);
      z = std::max(z, std::min(hx, hz) * p.k);
    }
    dl->AddConvexPolyFilled(c, 4, on ? IM_COL32(240, 190, 70, 255) : IM_COL32(90, 140, 210, 255));
    dl->AddLine(q, {q.x + std::sin(t) * 16 * s, q.y + std::cos(t) * 16 * s}, IM_COL32_WHITE, 2 * s);  // (its front)
    label({q.x, q.y + 9 * s}, RoomThingName(o.file), IM_COL32(190, 210, 240, 255));
    if (hot && near_to(q, z * 1.2f)) over = kObject, over_index = i;
  }
  for (int i = 0; i < int(r.weapons.size()); ++i) {
    const auto& o = r.weapons[size_t(i)];
    const ImVec2 q = p.At(o.x, o.z);
    const bool on = g_pick == kWeapon && g_index == i;
    dl->AddCircleFilled(q, 7 * s, on ? IM_COL32(240, 190, 70, 255) : IM_COL32(200, 80, 80, 255));
    label({q.x, q.y + 8 * s}, WeaponName(o.weapon), IM_COL32(240, 180, 180, 255));
    if (hot && near_to(q, 11 * s)) over = kWeapon, over_index = i;
  }
  for (int i = 0; i < int(r.effects.size()); ++i) {
    const auto& o = r.effects[size_t(i)];
    const ImVec2 q = p.At(o.x, o.z);
    dl->AddCircle(q, 8 * s, g_pick == kEffect && g_index == i ? IM_COL32(240, 190, 70, 255) : IM_COL32(170, 130, 230, 255), 0, 3 * s);
    label({q.x, q.y + 9 * s}, o.kind, IM_COL32(210, 190, 245, 255));
    if (hot && near_to(q, 12 * s)) over = kEffect, over_index = i;
  }
  for (int i = 0; i < int(g_w.doors.size()) * 2; ++i) {
    const RoomDoor& d = g_w.doors[size_t(i / 2)];
    const DoorEnd &e = i & 1 ? d.b : d.a, &to = i & 1 ? d.a : d.b;
    if (e.room != g_room) continue;
    const ImVec2 q = DoorAt(r, e, p);
    const bool on = g_pick == kDoorEnd && g_index == i, side = e.wall == Wall::kLeft || e.wall == Wall::kRight;
    const float lx = side ? 5 * s : 0.7f * p.k, ly = side ? 0.7f * p.k : 5 * s;
    dl->AddRectFilled({q.x - lx, q.y - ly}, {q.x + lx, q.y + ly}, on ? IM_COL32(240, 190, 70, 255) : IM_COL32(170, 115, 70, 255), 2 * s);
    const std::string t = to.room < int(g_w.rooms.size()) ? g_w.rooms[size_t(to.room)].name : "?";
    label({q.x, e.wall == Wall::kFront ? q.y + 7 * s : q.y - ly - 18 * s}, t, IM_COL32(235, 200, 160, 255));
    if (hot && near_to(q, std::max(12 * s, 0.7f * p.k))) over = kDoorEnd, over_index = i;
  }
  const float mx = (mouse.x - p.mid.x) / p.k, mz = (p.mid.y - mouse.y) / p.k;
  float along = 0, off = 0;
  const Wall wall = NearWall(r, mx, mz, &along, &off);
  if (!payload.empty()) {
    ev.what = Event::kDropped, ev.payload = payload;
    ev.spot = {std::clamp(mx, -r.width / 2, r.width / 2), std::clamp(mz, -r.depth / 2, r.depth / 2), off < 1.0f, wall, along};
    return ev;
  }
  const bool at_wall = hot && over == kNothing && off < 0.8f;
  if (at_wall) {
    dl->AddCircle(mouse, 9 * s, IM_COL32(235, 200, 160, 255), 0, 2 * s);
    ImGui::SetTooltip("Click: a door in the %s", kWallText[int(wall)]);
  } else if (over != kNothing) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    if (over == kDoorEnd) ImGui::SetTooltip("Drag it along the walls. Double-click: go into that room");
  }
  if (hot && ImGui::IsMouseClicked(0)) {
    g_pick = over, g_index = over_index, drag = over, drag_index = over_index, grab = mouse;
    if (at_wall) ev.what = Event::kWallClicked, ev.spot = {mx, mz, true, wall, along};
  }
  if (hot && over == kDoorEnd && ImGui::IsMouseDoubleClicked(0)) {
    drag = kNothing, ev.what = Event::kEnterDoor;
    return ev;
  }
  if (!ImGui::IsMouseDown(0)) {
    if (drag != kNothing) ev.what = Event::kMoved;
    drag = kNothing;
  }
  if (drag != kNothing && std::hypot(mouse.x - grab.x, mouse.y - grab.y) > 3 * s) {
    const auto snap = [](float v) { return std::round(v * 4) / 4; };
    const float x = snap(std::clamp(mx, -r.width / 2 + 1, r.width / 2 - 1)), z = snap(std::clamp(mz, -r.depth / 2 + 1, r.depth / 2 - 1));
    if (drag == kObject && drag_index < int(r.objects.size())) r.objects[size_t(drag_index)].x = x, r.objects[size_t(drag_index)].z = z, Settle(r, r.objects[size_t(drag_index)], true);
    if (drag == kWeapon && drag_index < int(r.weapons.size())) r.weapons[size_t(drag_index)].x = x, r.weapons[size_t(drag_index)].z = z;
    if (drag == kEffect && drag_index < int(r.effects.size())) r.effects[size_t(drag_index)].x = x, r.effects[size_t(drag_index)].z = z;
    if (drag == kDoorEnd && drag_index < int(g_w.doors.size()) * 2) {
      RoomDoor& d = g_w.doors[size_t(drag_index / 2)];
      DoorEnd& e = drag_index & 1 ? d.b : d.a;
      const float most = HalfOf(r, wall) - 1.5f;
      e.wall = wall, e.along = snap(std::clamp(along, -most, most));
    }
    Touch();
  }
  return ev;
}

// ---- what the plan or the 3D view was asked to do

void Handle(const Event& ev) {
  static Spot door;
  const auto snap = [](float v) { return std::round(v * 4) / 4; };
  RoomSpec& r = g_w.rooms[size_t(g_room)];
  bool ask = ev.what == Event::kWallClicked;
  if (ask) door = ev.spot;
  if (ev.what == Event::kDropped) {
    const size_t bar = ev.payload.find('|');
    const std::string kind = ev.payload.substr(0, bar), what = bar == std::string::npos ? "" : ev.payload.substr(bar + 1);
    const float x = snap(std::clamp(ev.spot.x, -r.width / 2 + 0.75f, r.width / 2 - 0.75f)), z = snap(std::clamp(ev.spot.z, -r.depth / 2 + 0.75f, r.depth / 2 - 0.75f));
    if (kind == "object") {
      AddObject(what, ev.spot.x, ev.spot.z);
    } else if (kind == "weapon") {
      r.weapons.push_back({what, x, z, 0}), g_pick = kWeapon, g_index = int(r.weapons.size()) - 1, Touch();
    } else if (kind == "effect") {
      RoomEffect e;
      e.kind = what, e.x = x, e.z = z, e.y = EffectHeight(what);
      r.effects.push_back(e), g_pick = kEffect, g_index = int(r.effects.size()) - 1, Touch();
    } else {
      ask = true, door = ev.spot;  // (dropped on the floor: the nearest wall)
    }
  }
  if (ev.what == Event::kMoved && g_pick == kObject && g_index < int(r.objects.size())) {
    RoomObject& o = r.objects[size_t(g_index)];
    if (const std::string why = InTheWay(g_w, g_room, o); !why.empty() && MoveOutOfTheWay(g_w, g_room, o)) Status(kIn + why + ", so it was moved next to it."), Touch();
  }
  if (ev.what == Event::kMoved && g_pick == kDoorEnd && g_index < int(g_w.doors.size()) * 2) {  // (never on top of another door)
    DoorEnd& e = g_index & 1 ? g_w.doors[size_t(g_index / 2)].b : g_w.doors[size_t(g_index / 2)].a;
    const DoorEnd was = e;
    e.along = 1e6f;
    if (float at; FreePlace(g_room, was.wall, was.along, at)) e.along = std::fabs(at - was.along) < 0.3f ? was.along : at;
    else e.along = was.along;
    Touch();
  }
  if (ev.what == Event::kEnterDoor && g_pick == kDoorEnd && g_index < int(g_w.doors.size()) * 2) {
    const RoomDoor& d = g_w.doors[size_t(g_index / 2)];
    g_room = g_index & 1 ? d.a.room : d.b.room, g_pick = kNothing;
  }
  if (ask) ImGui::OpenPopup("new_door");
  if (!ImGui::BeginPopup("new_door")) return;
  ImGui::Text("A door in the %s. Where does it lead?", kWallText[int(door.wall)]);
  ImGui::Separator();
  if (int(g_w.rooms.size()) < kMaxRooms && ImGui::Selectable("A new room")) {
    const int from = g_room, to = AddRoom();
    if (AddDoor(from, door.wall, door.along, to)) g_room = to, g_pick = kNothing;
    else DeleteRoom(to), g_room = from;
  }
  for (int i = 0; i < int(g_w.rooms.size()); ++i)
    if (i != g_room && ImGui::Selectable((g_w.rooms[size_t(i)].name + "##to" + std::to_string(i)).c_str())) AddDoor(g_room, door.wall, door.along, i);
  ImGui::Separator();
  if (ImGui::Selectable("No door here")) ImGui::CloseCurrentPopup();
  ImGui::EndPopup();
}

// ---- the things to drag in

void Palette(float height) {
  struct Tile { std::string payload, name, thumb; bool effect = false; };
  static std::string open = "Backstage";
  std::vector<std::string> tabs;
  for (const auto& t : RoomThings())
    if (std::find(tabs.begin(), tabs.end(), t.group) == tabs.end()) tabs.push_back(t.group);
  for (const char* t : {"Weapons", "Effects", "Doors", "My models"}) tabs.push_back(t);
  static std::string want;
  if (ImGui::BeginTabBar("things", ImGuiTabBarFlags_FittingPolicyScroll)) {
    for (const auto& t : tabs)
      if (ImGui::BeginTabItem(t.c_str(), nullptr, want == t ? ImGuiTabItemFlags_SetSelected : 0)) open = t, ImGui::EndTabItem();
    want.clear();
    ImGui::EndTabBar();
  }
  static size_t mine = 0;
  if (g_mine.size() > mine) want = "My models";
  mine = g_mine.size();
  std::vector<Tile> tiles;
  if (open == "Weapons") {
    for (const auto& w : g_stock) tiles.push_back({"weapon|" + std::to_string(w.id), w.name, "weapon:" + std::to_string(w.id)});
    static std::vector<std::string> mods;
    static int read = -1000;
    if (ImGui::GetFrameCount() - read > 300) {  // (now and then: one may be installed meanwhile)
      read = ImGui::GetFrameCount(), mods.clear();
      std::error_code ec;
      for (const auto& e : fs::directory_iterator(fs::path(g_game) / L"Mods" / L"Weapons", ec))
        if (fs::exists(e.path() / L"weapon.pac", ec)) mods.push_back(PathStr(e.path().filename()));
    }
    for (const auto& m : mods) tiles.push_back({"weapon|" + m, m, WeaponWhat(m)});
  } else if (open == "Effects") {
    for (const auto& k : EffectKinds()) tiles.push_back({"effect|" + k, k, k, true});
  } else if (open == "Doors") {
    tiles.push_back({"door|", "Door", ""});
  } else if (open == "My models") {
    for (const auto& f : g_mine) tiles.push_back({"object|" + f, RoomThingName(f), f});
  } else {
    for (const auto& t : RoomThings())
      if (t.group == open) tiles.push_back({"object|" + t.what, t.name, t.what});
  }
  ImGui::BeginChild("tiles", ImVec2(0, height), false);
  const float s = g_scale, size = 78 * s, tall = size + 2.1f * ImGui::GetTextLineHeight(), right = ImGui::GetContentRegionAvail().x;
  float x = 0;
  const auto next = [&] {
    if (x > 0 && x + size <= right) ImGui::SameLine(x);
    else x = 0;
    x += size + 10 * s;
  };
  ImDrawList* dl = ImGui::GetWindowDrawList();
  if (open == "My models") {
    next();
    if (ImGui::Button("Add your\nown 3D\nmodel...", ImVec2(size, size)))
      for (const auto& f : PickFiles(L"3D models", kModel, 1)) {
        ImportObject(f);
        if (Busy()) break;  // (one at a time)
      }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("FBX and OBJ straight away. Blender, glTF, STL, PLY and USD files too, when Blender is installed.\nOr drop the files from Explorer onto the room.");
  }
  for (const auto& t : tiles) {
    next();
    ImGui::PushID(t.payload.c_str());
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const bool click = ImGui::InvisibleButton("tile", ImVec2(size, tall));
    const bool hot = ImGui::IsItemHovered();
    if (ImGui::BeginDragDropSource()) {
      ImGui::SetDragDropPayload(kPayload, t.payload.data(), t.payload.size());
      ImGui::TextUnformatted(t.name.c_str());
      ImGui::EndDragDropSource();
    } else if (hot) {
      ImGui::SetTooltip("%s\nDrag it into the room, or click to add it", t.name.c_str());
    }
    if (ImGui::IsItemVisible()) {
      dl->AddRectFilled(at, {at.x + size, at.y + size}, hot ? IM_COL32(66, 70, 82, 255) : IM_COL32(42, 45, 53, 255), 6 * s);
      if (const ImTextureID id = t.effect ? EffectThumb(t.thumb) : t.thumb.empty() ? 0 : Thumb(t.thumb)) dl->AddImageRounded(id, {at.x + 2, at.y + 2}, {at.x + size - 2, at.y + size - 2}, {0, 0}, {1, 1}, IM_COL32_WHITE, 5 * s);
      else if (t.payload == "door|") dl->AddRectFilled({at.x + size * 0.3f, at.y + size * 0.12f}, {at.x + size * 0.7f, at.y + size * 0.9f}, IM_COL32(170, 115, 70, 255), 3 * s), dl->AddCircleFilled({at.x + size * 0.63f, at.y + size * 0.52f}, 3 * s, IM_COL32(240, 220, 160, 255));
      else dl->AddText({at.x + size / 2 - ImGui::CalcTextSize("...").x / 2, at.y + size / 2}, IM_COL32(160, 162, 170, 255), "...");
      dl->PushClipRect(at, {at.x + size, at.y + tall}, true);
      dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.86f, {at.x + 2, at.y + size + 2}, IM_COL32(215, 217, 224, 255), t.name.c_str(), nullptr, size - 2);
      dl->PopClipRect();
    }
    ImGui::PopID();
    if (click) {
      const RoomSpec& r = g_w.rooms[size_t(g_room)];
      const int n = int(r.objects.size() + r.weapons.size() + r.effects.size());
      Event e;
      e.what = Event::kDropped, e.payload = t.payload;
      e.spot.x = float(n % 5 - 2) * 1.5f, e.spot.z = std::min(r.depth / 2 - 1.5f, 3.4f + float(n / 5 % 3));
      ImGui::EndChild();
      return Handle(e);
    }
  }
  ImGui::EndChild();
}

// ---- the settings

// ---- the settings

void LookCombo(const char* label, std::string& look) {
  const auto& pats = RoomPatterns();
  const bool own = std::find(pats.begin(), pats.end(), look) == pats.end();
  ImGui::SetNextItemWidth(220 * g_scale);
  if (!ImGui::BeginCombo(label, own ? FileName(Wide(look)).c_str() : look.c_str())) return;
  for (const auto& n : pats)
    if (ImGui::Selectable(n.c_str(), n == look)) look = n, Touch();
  ImGui::Separator();
  if (ImGui::Selectable("My own picture...", own))
    if (const auto f = PickFile(false, L"A picture that repeats", kPictureFilter, 1); !f.empty()) look = Utf8(f), Touch();
  ImGui::EndCombo();
}

bool Slider(const char* label, float& v, float lo, float hi, const char* fmt) {
  ImGui::SetNextItemWidth(220 * g_scale);
  if (!ImGui::SliderFloat(label, &v, lo, hi, fmt, ImGuiSliderFlags_AlwaysClamp)) return false;
  Touch();
  return true;
}

void WeaponPick(std::string& weapon, const char* label, bool none = false) {
  ImGui::SetNextItemWidth(220 * g_scale);
  if (!ImGui::BeginCombo(label, none && weapon.empty() ? "nothing" : WeaponName(weapon).c_str())) return;
  if (none && ImGui::Selectable("nothing", weapon.empty())) weapon.clear(), Touch();
  for (const auto& s : g_stock)
    if (ImGui::Selectable((s.name + "##" + std::to_string(s.id)).c_str(), std::to_string(s.id) == weapon)) weapon = std::to_string(s.id), Touch();
  std::error_code ec;
  bool head = false;
  for (const auto& e : fs::directory_iterator(fs::path(g_game) / L"Mods" / L"Weapons", ec)) {
    if (!fs::exists(e.path() / L"manifest.txt", ec)) continue;
    const std::string id = PathStr(e.path().filename());
    if (!head) ImGui::SeparatorText("Your installed weapon mods"), head = true;
    if (ImGui::Selectable((id + "##mod").c_str(), id == weapon)) weapon = id, Touch();
  }
  ImGui::EndCombo();
}

// What an object does when somebody hits it.
void DrawReacts(RoomObject& o) {
  ImGui::TextUnformatted("When someone hits it:");
  const auto choice = [&](const char* text, const char* does, const char* more) {
    if (ImGui::RadioButton(text, o.does == does)) o.does = does, Touch();
    Hint(more);
  };
  choice("Nothing", "", "It stays as it is.");
  choice("It breaks", "break", "It is gone, or something broken lies in its place.");
  choice("It tips over", "tip", "It falls over, away from the one who hit it. With a wall behind it, it falls along the wall.");
  choice("It falls down", "drop", "For things that hang: a lamp, a sign, a box on a wall. Lift it off the floor first, but keep its lower edge under 1.7 m or nobody can hit it.");
  if (o.does.empty()) return;
  ImGui::SetNextItemWidth(220 * g_scale);
  if (ImGui::SliderInt("Hits it takes", &o.hits, 1, 10, "%d", ImGuiSliderFlags_AlwaysClamp)) Touch();
  Hint("Strikes, a hit with a weapon, and somebody thrown into it all count.");
  if (o.does == "break") {
    ImGui::SetNextItemWidth(220 * g_scale);
    if (ImGui::BeginCombo("What is left of it", o.broken.empty() ? "nothing" : RoomThingName(o.broken).c_str())) {
      if (ImGui::Selectable("nothing", o.broken.empty())) o.broken.clear(), Touch();
      if (ImGui::Selectable("My own 3D model (.fbx, .obj)..."))
        if (const auto f = PickFile(false, L"What is left of it", kBroken, 1); !f.empty()) o.broken = Utf8(f), Touch();
      ImGui::Separator();
      for (const auto& t : RoomThings())
        if (t.what != "builtin:block" && ImGui::Selectable((t.name + "##" + t.what).c_str(), t.what == o.broken)) o.broken = t.what, Touch();
      ImGui::EndCombo();
    }
    Hint("It gets the size and turn of the whole one, so make your own broken model as big as the whole one.");
  }
  if (o.does != "break" || !o.broken.empty())
    if (ImGui::Checkbox("It fades away after three seconds", &o.vanish)) Touch();
  WeaponPick(o.leaves, "Weapon it leaves", true);
  std::wstring sound = Wide(o.sound);
  if (FileRow("Its sound", sound, "none", kLoop, 1, "Plays once, when it happens.", 120)) o.sound = Utf8(sound), Touch();
  if (ImGui::Button("Show me")) ShowWhatItDoes(g_index);
  ImGui::SameLine();
  ImGui::TextDisabled("It is whole again when you come back to the room.");
}

void DrawPicked() {
  RoomSpec& r = g_w.rooms[size_t(g_room)];
  bool gone = false;
  if (g_pick == kObject && g_index < int(r.objects.size())) {
    RoomObject& o = r.objects[size_t(g_index)];
    const bool block = o.file == "builtin:block", ours = RoomThingOf(o.file) != nullptr;
    ImGui::SeparatorText(RoomThingName(o.file).c_str());
    if (o.scale <= 0) return ImGui::TextDisabled("Loading...");
    const RoomModel* m = ModelOf(o.file, o.tip, o.picture);
    bool sized = Slider("Turn", o.turn, 0, 359, "%.0f degrees");
    if (block) {
      sized |= Slider("Wide", o.stretch[0], 0.2f, 30, "%.1f m");
      sized |= Slider("Deep", o.stretch[2], 0.2f, 30, "%.1f m");
      ImGui::TextDisabled("Nobody sees it in the game, and nobody gets past it.");
    } else {
      ImGui::SetNextItemWidth(220 * g_scale);
      if (ImGui::SliderFloat("Size", &o.scale, 0.01f, 100, "%.2f x", ImGuiSliderFlags_Logarithmic)) o.scale = std::clamp(o.scale, 0.0001f, 10000.0f), sized = true, Touch();
      if (m) {
        ImGui::TextDisabled("%.1f m wide, %.1f m high, %.1f m deep", (m->hi[0] - m->lo[0]) / 10 * o.scale * o.stretch[0], (m->hi[1] - m->lo[1]) / 10 * o.scale * o.stretch[1],
                            (m->hi[2] - m->lo[2]) / 10 * o.scale * o.stretch[2]);
        Hint("A man is about 1.9 m high.");
      }
      Slider("Height off the floor", o.y, 0, 10, "%.1f m");
      if (ImGui::TreeNode("Stretch it")) {
        sized |= Slider("Wider", o.stretch[0], 0.2f, 5, "%.2f x");
        sized |= Slider("Higher", o.stretch[1], 0.2f, 5, "%.2f x");
        sized |= Slider("Deeper", o.stretch[2], 0.2f, 5, "%.2f x");
        ImGui::TreePop();
      }
      std::wstring pic = Wide(o.picture);
      if (FileRow("Own picture", pic, "its own look", kPictureFilter, 1, "One picture over all of it, in place of its own.", 120)) o.picture = Utf8(pic), Touch();
      if (!ours && ImGui::Button("Tip it over")) o.tip = (o.tip + 1) & 3, sized = true, Touch();
      if (!ours && ImGui::IsItemHovered()) ImGui::SetTooltip("Lies on its side or stands on its head? Press until it stands right.");
      ImGui::TextUnformatted("When someone walks into it:");
      const auto choice = [&](const char* text, const char* hit, const char* more) {
        if (ImGui::RadioButton(text, o.hit == hit)) o.hit = hit, Touch();
        Hint(more);
      };
      choice("They are stopped (automatic)", "auto", "A wall is put round its shape for you. Right for almost everything.");
      choice("They are stopped by a plain box", "box", "A simple box round all of it.");
      choice("Its exact shape", "exact", "For arches, frames and tunnels one can walk through. Only for simple models.");
      choice("They walk straight through", "none", "For posters, carpets, and things nobody should get stuck on.");
      ImGui::TextDisabled("The blue shape in the 3D view is what stops people.");
      ImGui::Spacing();
      DrawReacts(o);
    }
    if (sized) Settle(r, o, false);
    if (ImGui::Button("Another one like it")) return CopyPicked();
    ImGui::SameLine();
    if (ImGui::Button("Delete it")) return void(DeletePicked());
  } else if (g_pick == kWeapon && g_index < int(r.weapons.size())) {
    RoomWeapon& o = r.weapons[size_t(g_index)];
    ImGui::SeparatorText(("Weapon: " + WeaponName(o.weapon)).c_str());
    WeaponPick(o.weapon, "Weapon");
    Slider("Turn", o.turn, 0, 359, "%.0f deg");
    if (ImGui::Button("Another one like it")) return CopyPicked();
    ImGui::SameLine();
    if ((gone = ImGui::Button("Delete it"))) r.weapons.erase(r.weapons.begin() + g_index);
  } else if (g_pick == kEffect && g_index < int(r.effects.size())) {
    RoomEffect& o = r.effects[size_t(g_index)];
    ImGui::SeparatorText(("Effect: " + o.kind).c_str());
    ImGui::SetNextItemWidth(220 * g_scale);
    if (ImGui::BeginCombo("Kind", o.kind.c_str())) {
      for (const auto& k : EffectKinds())
        if (ImGui::Selectable(k.c_str(), k == o.kind)) o.kind = k, o.y = EffectHeight(k), Touch();
      ImGui::EndCombo();
    }
    ImGui::SameLine();
    std::wstring pic = Wide(o.picture);
    if (FileRow("Own picture", pic, "the usual one", kPictureFilter, 1, "A PNG with transparency.", 120)) o.picture = Utf8(pic), Touch();
    Slider("Size", o.size, 0.25f, 4, "%.2f x");
    ImGui::SameLine();
    if (ImGui::ColorEdit3("Colour", o.tint, ImGuiColorEditFlags_NoInputs)) Touch();
    Slider("Amount", o.strength, 0.25f, 4, "%.2f x");
    Slider("Height off the floor", o.y, 0, 10, "%.1f m");
    if (ImGui::Button("Another one like it")) return CopyPicked();
    ImGui::SameLine();
    if ((gone = ImGui::Button("Delete it"))) r.effects.erase(r.effects.begin() + g_index);
  } else if (g_pick == kDoorEnd && g_index < int(g_w.doors.size()) * 2) {
    RoomDoor& d = g_w.doors[size_t(g_index / 2)];
    const DoorEnd& to = g_index & 1 ? d.a : d.b;
    ImGui::SeparatorText(("Door to " + g_w.rooms[size_t(to.room)].name).c_str());
    if (ImGui::Button("Go into that room")) {
      g_room = to.room, g_index ^= 1;
      return;
    }
    if (ImGui::Checkbox("Draw a door on the wall", &d.draw)) Touch();
    Hint("Off when your own 3D model has a door there already. A door on the camera side is never drawn: no wall stands there.");
    if ((gone = ImGui::Button("Delete the door (both sides)"))) g_w.doors.erase(g_w.doors.begin() + g_index / 2);
  } else {
    g_pick = kNothing;
  }
  if (gone) g_pick = kNothing, Touch();
}

void DrawRoom() {
  RoomSpec& r = g_w.rooms[size_t(g_room)];
  ImGui::PushID(g_room);
  Text("Room's name", r.name);
  bool sized = Slider("Width", r.width, kRoomMin, kRoomMaxWide, "%.0f m");
  sized |= Slider("Depth", r.depth, kRoomMin, kRoomMaxDeep, "%.0f m");
  if (sized) r.width = std::round(r.width), r.depth = std::round(r.depth), Tidy(g_room);
  std::wstring model = Wide(r.model);
  if (r.model.empty()) {
    Slider("Wall height", r.height, 2.5f, 12, "%.1f m");
    LookCombo("Floor", r.floor);
    LookCombo("Walls", r.walls);
  }
  if (FileRow("Own 3D room", model, "none: the plain room", kModel, 1, "A 3D model of the whole room, its middle at 0,0 on the floor. Its lowest floor must be at height 0: a dropped weapon lands at that height, also over a pit or steps down.")) {
    if (model.empty()) r.model.clear(), Touch();
    else Import(model, [k = g_room](const std::string& f) {
      if (k < int(g_w.rooms.size())) g_w.rooms[size_t(k)].model = f, Touch();
    });
  }
  if (!r.model.empty()) {
    Slider("Model's size", r.model_scale, 0.05f, 20, "%.2f x");
    Slider("Model's turn", r.model_turn, 0, 359, "%.0f deg");
    bool own = r.solid != "box";  // (the model's, or a file of walls that came with a converted room)
    if (ImGui::Checkbox("Use the model's own walls", &own)) r.solid = own ? "model" : "box", Touch();
    Hint("Off: men are kept inside Width x Depth. On: the model's upright faces stop them too.");
  }
  Slider("Light", r.brightness, 0.2f, 1.5f, "%.2f");
  ImGui::SetNextItemWidth(220 * g_scale);
  if (ImGui::ColorEdit3("Light's colour", r.tint, ImGuiColorEditFlags_NoInputs)) Touch();
  ImGui::Spacing();
  if (ImGui::Button("+ Sound"))
    if (const auto f = PickFile(false, L"A sound that plays on in this room", kLoop, 1); !f.empty()) r.sounds.push_back({Utf8(f), 1}), Touch();
  Hint("A sound that plays over and over while you are in this room: wind, a crowd far off, machines.");
  for (size_t i = 0; i < r.sounds.size(); ++i) {
    ImGui::PushID(int(i) + 1000);
    Slider(FileName(Wide(r.sounds[i].file)).c_str(), r.sounds[i].level, 0, 2, "%.2f");
    ImGui::SameLine();
    if (ImGui::SmallButton("x")) r.sounds.erase(r.sounds.begin() + long(i)), Touch(), --i;
    ImGui::PopID();
  }
  ImGui::PopID();
}

void TestRun();

void Draw() {
  LoadStock();
  TestRun();
  FinishNew();
  KeepStep();
  Heading("Room Maker", "Your own backstage: one room, or several you walk between through doors.");
  if (g_w.rooms.empty()) {
    ImGui::TextUnformatted("Start with:");
    for (int i = 0; i < int(RoomTemplates().size()); ++i)
      if (ImGui::Button(RoomTemplates()[size_t(i)].c_str(), ImVec2(320 * g_scale, 44 * g_scale))) {
        const std::string author = g_w.author;
        g_w = RoomTemplate(i), g_w.author = author, g_room = 0, Touch();
      }
    ImGui::TextDisabled("Everything in it can be changed after.");
    return;
  }
  g_room = std::clamp(g_room, 0, int(g_w.rooms.size()) - 1);
  for (const auto& f : std::exchange(g_incoming, {})) {
    if (IsModelFile(f)) ImportObject(f);
    else AddObject("builtin:poster", 0, g_w.rooms[size_t(g_room)].depth / 2 - 0.2f, Utf8(f)), Status("Your picture hangs on the back wall as a poster. Drag it where you want it.");
  }
  std::vector<Problem> problems;
  Problems(problems);
  const float w = ImGui::GetContentRegionAvail().x, left = std::clamp(w * 0.33f, 400 * g_scale, 560 * g_scale);
  BeginPane("room_left", ImVec2(left, -48 * g_scale), false);
  if (g_pick != kNothing) {  // (what is picked comes first)
    ImGui::PushID("picked");
    DrawPicked();
    ImGui::PopID();
    ImGui::Dummy(ImVec2(0, 8 * g_scale));
  }
  DrawProblems(problems);
  Text("Name", g_w.name, "the text in the game's menu");
  Text("Author (optional)", g_w.author);
  Text("Version (optional)", g_w.version, "1.0");
  ImGui::TextDisabled("To play online, everyone needs the same mod file: share the finished .svrmod.");
  ImGui::SeparatorText("Rooms");
  for (int i = 0; i < int(g_w.rooms.size()); ++i) {
    const std::string n = g_w.rooms[size_t(i)].name + "##room" + std::to_string(i);
    const float wide = ImGui::CalcTextSize(g_w.rooms[size_t(i)].name.c_str()).x + 24 * g_scale;
    if (i && ImGui::GetItemRectMax().x + wide < ImGui::GetWindowPos().x + left - 20 * g_scale) ImGui::SameLine();
    const bool on = i == g_room;
    if (on) PushAccent();
    if (ImGui::Button(n.c_str())) g_room = i, g_pick = kNothing;
    if (on) PopAccent();
    if (i == 0 && ImGui::IsItemHovered()) ImGui::SetTooltip("The match starts here");
  }
  ImGui::BeginDisabled(int(g_w.rooms.size()) >= kMaxRooms);
  if (ImGui::Button("+ Add a room")) {
    const int from = g_room, to = AddRoom();
    AddDoor(from, Wall::kRight, 0, to);
    g_room = to, g_pick = kNothing;
  }
  ImGui::EndDisabled();
  ImGui::SameLine();
  ImGui::TextDisabled("(with a door from this one)");
  if (g_w.rooms.size() > 1) {
    ImGui::SameLine();
    if (ImGui::Button("Delete this room")) ImGui::OpenPopup("delete_room");
    if (ImGui::BeginPopup("delete_room")) {
      ImGui::Text("Delete %s and its doors?", g_w.rooms[size_t(g_room)].name.c_str());
      if (ImGui::Button("Delete")) DeleteRoom(g_room), ImGui::CloseCurrentPopup();
      ImGui::SameLine();
      if (ImGui::Button("Keep it")) ImGui::CloseCurrentPopup();
      ImGui::EndPopup();
    }
  }
  DrawRoom();
  ImGui::SeparatorText("Music");
  if (ImGui::Button("+ Songs"))
    for (const auto& f : PickFiles(L"Songs for the match", kSong, 1)) g_w.music.push_back(Utf8(f)), Touch();
  Hint("MP3 files. Left empty, the game's own music plays.");
  for (size_t i = 0; i < g_w.music.size(); ++i) {
    ImGui::PushID(int(i) + 2000);
    if (ImGui::SmallButton("x")) g_w.music.erase(g_w.music.begin() + long(i)), Touch(), --i;
    else ImGui::SameLine(), ImGui::TextUnformatted(FileName(Wide(g_w.music[i])).c_str());
    ImGui::PopID();
  }
  if (!g_w.music.empty()) Slider("Music's level", g_w.music_level, 0, 2, "%.2f");
  EndPane();
  g_room = std::clamp(g_room, 0, int(g_w.rooms.size()) - 1);
  ImGui::SameLine();
  ImGui::BeginChild("room_view", ImVec2(0, -48 * g_scale), false);
  if (ImGui::RadioButton("3D", g_view3d)) g_view3d = true;
  ImGui::SameLine();
  if (ImGui::RadioButton("Floor plan", !g_view3d)) g_view3d = false;
  ImGui::SameLine(0, 24 * g_scale);
  ImGui::BeginDisabled(g_undo.empty());
  bool undo = ImGui::Button("Undo");
  ImGui::EndDisabled();
  ImGui::SameLine();
  ImGui::BeginDisabled(g_redo.empty());
  bool redo = ImGui::Button("Redo");
  ImGui::EndDisabled();
  if (g_view3d) {
    ImGui::SameLine(0, 24 * g_scale);
    if (ImGui::Button("Whole room")) LookAtRoom(false);
    ImGui::SameLine();
    if (ImGui::Button("From above")) LookAtRoom(true);
    ImGui::SameLine(0, 24 * g_scale);
    ImGui::Checkbox("Show what stops people", &g_show_hits);
  }
  ImGui::SameLine(0, 24 * g_scale);
  room_preview::PageButton(g_w, g_room);
  const ImGuiIO& io = ImGui::GetIO();
  if (!io.WantTextInput && !room_preview::Focused() && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId)) {
    undo |= io.KeyCtrl && !io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_Z);
    redo |= io.KeyCtrl && (ImGui::IsKeyPressed(ImGuiKey_Y) || (io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_Z)));
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_D, false)) CopyPicked();
    if (ImGui::IsKeyPressed(ImGuiKey_Delete, false)) DeletePicked();
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) g_pick = kNothing;
  }
  if (undo) Step(g_undo, g_redo);
  else if (redo) Step(g_redo, g_undo);
  const ImVec2 room = ImGui::GetContentRegionAvail();
  const float line = ImGui::GetTextLineHeightWithSpacing(), tiles = std::clamp(room.y * 0.22f, 120 * g_scale, 240 * g_scale);
  const float tall = std::max(160.0f, room.y - tiles - ImGui::GetFrameHeightWithSpacing() - line - 12 * g_scale);
  ImGui::BeginGroup();
  const Event ev = g_view3d ? room_view::Draw(g_w, g_room, g_pick, g_index, room.x, tall) : DrawPlan(room.x, tall);
  ImGui::EndGroup();
  if (std::vector<std::wstring> dropped; DroppedOnLastItem(dropped))
    for (const auto& f : dropped) {
      if (IsModelFile(f)) {
        ImportObject(f);
        if (Busy()) break;  // (one at a time)
      } else if (Image im; LoadImageFile(Utf8(f), im)) {
        AddObject("builtin:poster", 0, g_w.rooms[size_t(g_room)].depth / 2 - 0.2f, Utf8(f));
        Status("Your picture hangs on the back wall as a poster. Drag it where you want it.");
      } else {
        Status(FileName(f) + " can't be used here. Drop a 3D model (FBX, OBJ, Blender, glTF, STL, PLY, USD, a 2K game's .mdl) or a picture.");
      }
    }
  ImGui::TextDisabled(g_view3d ? "Drag things to move them   Drag the empty room: look round   Wheel: closer   Middle button: slide   Click a wall: a door   Del: delete"
                               : "Drag things to move them   Click a wall: a new door   Del: delete");
  Handle(ev);
  Palette(tiles);
  ImGui::EndChild();
  switch (ModButtons(problems, false)) {
    case 1: SavePack(); break;
    case 2: InstallPack(); break;
  }
}

void Reset() { g_w = RoomWorld(), g_room = 0, g_pick = kNothing, g_built = Built(), g_mine.clear(), ForgetSteps(); }

// Every file the rooms use, as `each(path)` may change it.
template <class F>
void EachFile(RoomWorld& w, F each) {
  const auto& pats = RoomPatterns();
  for (auto& r : w.rooms) {
    for (auto* look : {&r.floor, &r.walls})
      if (std::find(pats.begin(), pats.end(), *look) == pats.end()) each(*look, false);
    if (!r.model.empty()) each(r.model, true);
    if (r.solid != "box" && r.solid != "model") each(r.solid, true);
    for (auto& o : r.objects) {
      if (o.file.rfind("builtin:", 0) && o.file.rfind("game:", 0)) each(o.file, true);
      if (!o.picture.empty()) each(o.picture, false);
      if (!o.broken.empty() && o.broken.rfind("builtin:", 0) && o.broken.rfind("game:", 0)) each(o.broken, true);
      if (!o.sound.empty()) each(o.sound, false);
    }
    for (auto& s : r.sounds) each(s.file, false);
    for (auto& o : r.effects)
      if (!o.picture.empty()) each(o.picture, false);
  }
  for (auto& m : w.music) each(m, false);
}

void WriteProject(ProjectOut& out) {
  out.Key("name", g_w.name);
  out.Key("room_count", int(g_w.rooms.size()));
  if (out.keys_only) return;
  RoomWorld w = g_w;
  std::map<std::string, std::string> done;
  int n = 0;
  EachFile(w, [&](std::string& f, bool model) {
    if (const auto it = done.find(f); it != done.end()) return void(f = it->second);
    // (each in a folder of its own, under its own name: a model finds its pictures beside it by their names)
    const std::string dir = "rooms/f" + std::to_string(n) + "/";
    const fs::path src = fs::u8path(f);
    const std::string name = out.File("room_file" + std::to_string(n), src.wstring(), dir + PathStr(src.stem()));
    if (model && !name.empty()) {
      std::string ext = PathStr(src.extension());
      std::error_code ec;
      int k = 0;
      for (const auto& e : fs::directory_iterator(src.parent_path(), ec)) {
        std::string x = PathStr(e.path().extension());
        for (char& c : x) c = char(std::tolower(uint8_t(c)));
        const bool pic = x == ".png" || x == ".jpg" || x == ".jpeg" || x == ".tga" || x == ".bmp" || x == ".dds";
        const bool mtl = x == ".mtl" && e.path().stem() == src.stem();
        if (!(pic || mtl) || k >= 256 || !e.is_regular_file(ec) || e.file_size(ec) > (32u << 20)) continue;
        out.File("room_file" + std::to_string(n) + "_" + std::to_string(k++), e.path().wstring(), dir + PathStr(e.path().stem()));
      }
    }
    ++n;
    const std::string from = f;
    if (!name.empty()) f = name;
    done[from] = f;
  });
  const std::string t = RoomsToText(w);
  out.files.push_back({"rooms.txt", Bytes(t.begin(), t.end())});
}

bool Read(const ProjectIn& in, bool mod) {
  const ZipEntry* e = in.Find("rooms.txt");
  if (!e) return false;
  RoomWorld w;
  std::string err;
  if (!RoomsFromText(std::string(e->data.begin(), e->data.end()), "", w, &err)) return Log("rooms: " + err), false;
  for (const auto& f : in.files)  // (a model finds its pictures beside it)
    if (f.name.rfind("rooms/", 0) == 0) in.Extract(f.name);
  int missing = 0;
  EachFile(w, [&](std::string& f, bool) {
    while (!f.empty() && f[0] == '/') f.erase(0, 1);
    if (const std::wstring out = in.Extract(f); !out.empty()) f = Utf8(out);
    else ++missing;
  });
  if (missing) Status("Opened. " + std::to_string(missing) + " of its own files are not in the mod (it was made with an older Mod Maker): open your project instead, or pick them again.");
  g_w = std::move(w), g_room = 0, g_pick = kNothing, g_built = Built(), g_mine.clear(), ForgetSteps();
  for (const auto& room : g_w.rooms)
    for (const auto& o : room.objects)
      if (o.file.rfind("builtin:", 0) && o.file.rfind("game:", 0) && std::find(g_mine.begin(), g_mine.end(), o.file) == g_mine.end()) g_mine.push_back(o.file);
  return true;
}

// Test aid --room-test <rooms.txt | 0-2> [--test-room-save <file.svrmod | install>]
void TestRun() {
  if (g_test_spec.empty() || Busy()) return;
  const std::wstring spec = g_test_spec;
  g_test_spec.clear();
  if (spec.size() == 1) g_w = RoomTemplate(spec[0] - L'0');
  else {
    Bytes d;
    std::string err;
    if (!ReadFile(Utf8(spec), d) || !RoomsFromText(std::string(d.begin(), d.end()), PathStr(fs::path(spec).parent_path()), g_w, &err)) Log("test: rooms: " + err);
  }
  g_room = 0;
  std::vector<Problem> p;
  Problems(p);
  for (const auto& x : p) Log(std::string("test: ") + (x.error ? "ERROR " : "warning ") + x.text);
  if (g_test_save.empty()) return;
  if (g_test_save == L"3d") return;
  if (g_test_save == L"plan") return void(g_view3d = false);
  Build([] {
    if (g_test_save == L"install") InstallPack();
    else if (WriteFile(Utf8(g_test_save), ZipWrite(Files()))) Log("test: saved " + Utf8(g_test_save));
    PostMessageW(g_wnd, WM_CLOSE, 0, 0);
  });
}

}  // namespace

bool IsRoomMod(const std::vector<ZipEntry>& files) {
  for (const auto& f : files)
    if (f.name == "rooms.txt") return true;
  return false;
}

void TestStart(const std::wstring& spec, const std::wstring& save) { g_test_spec = spec, g_test_save = save; }

void AddFile(const std::wstring& file) {
  if (g_w.rooms.empty()) g_w = RoomTemplate(0), g_room = 0, Touch();
  g_incoming.push_back(file);
}

void OpenRooms(const std::wstring& file) {
  Bytes d;
  RoomWorld w;
  std::string err;
  if (!ReadFile(Utf8(file), d) || !RoomsFromText(std::string(d.begin(), d.end()), PathStr(fs::path(file).parent_path()), w, &err)) {
    Log("rooms: " + Utf8(file) + ": " + err);
    Status("These rooms can't be opened. The log below says more.");
    return;
  }
  ProjectNew(PageId::kRooms);
  Reset();
  g_w = std::move(w);
  Touch();
  GoTo(PageId::kRooms);
  Status("Opened: " + std::to_string(g_w.rooms.size()) + " rooms. Save it as a project or a .svrmod when you're done.");
}

PageHooks hooks = {"rooms", Draw, Problems, Reset, StateText, WriteProject, [](const ProjectIn& in) { return Read(in, false); },
                   [](const ProjectIn& in) { return Read(in, true); }};

}  // namespace room_page
}  // namespace mm
