// svrfmt/announce_desk.h
#include "announce_desk.h"

#include <algorithm>

#include "pac.h"
#include "jboy.h"
#include "object_reduce.h"
#include "weapon.h"

namespace svrfmt {

namespace {
// The weapons' entries of the game's pac\bg\bgEtc.pac (STG / WPON), as weapon.cpp reads them (its reader is its own).
bool DeskWpon(const std::string& bg_etc, std::vector<PachEntry>& kids, std::string* err) {
  auto fail = [&](const char* why) {
    if (err) *err = why;
    return false;
  };
  Bytes raw;
  Epac e;
  if (!ReadFile(bg_etc, raw)) return fail("the game's pac\\bg\\bgEtc.pac can't be read");
  if (!EpacRead(raw, e)) return fail("the game's pac\\bg\\bgEtc.pac is damaged");
  for (const auto& g : e.groups)
    if (g.type == "STG ")
      for (const auto& x : g.entries)
        if (x.name == "WPON" && PachRead(Unpack(x.data), kids)) return true;
  return fail("the game's pac\\bg\\bgEtc.pac has no weapons in it");
}
}  // namespace

bool ReadDeskStock(const std::string& bg_etc, DeskStock& out, std::string* err) {
  std::vector<PachEntry> kids;
  out = DeskStock();
  if (!DeskWpon(bg_etc, kids, err)) return false;
  for (const auto& k : kids) {
    if (k.id == uint32_t(kDeskModel)) out.desk = k.data;
    if (k.id == uint32_t(kDeskLidModel)) out.lid = k.data;
    if (k.id == 87) out.plain = k.data;
  }
  if (out.desk.empty() || out.lid.empty() || out.plain.empty()) {
    if (err) *err = "the game's pac\\bg\\bgEtc.pac has no announce table in it";
    return false;
  }
  for (const auto& t : WeaponTextures(out.desk)) out.desk_pictures.push_back(t.name);
  for (const auto& t : WeaponTextures(out.lid)) out.lid_pictures.push_back(t.name);
  return true;
}

const char* DeskPictureLabel(const std::string& texture) {
  static const struct { const char* name; const char* label; } kLabels[] = {
      {"ji_desk", "The desk's front and top"}, {"ji_meta", "Its metal parts"}, {"ji_bl", "Its black parts"},
      {"ji_mon", "The monitors"}, {"ji_top", "The cover's top"}};
  for (const auto& l : kLabels)
    if (texture.rfind(l.name, 0) == 0) return l.label;
  return "";
}

bool DeskWithPictures(const Bytes& stock, const Bytes& plain, const std::map<std::string, Image>& pictures, Bytes& pack, std::string* err) {
  WeaponShape s;  // (no file: the pack's own model, as the Weapons page's "one of the game's weapons")
  s.pictures = pictures;
  WeaponReport rep;
  return MakeWeapon(stock, plain, s, pack, rep, err);
}

namespace {
bool DeskParts(const Bytes& pack, std::vector<PachEntry>& kids, Model& model) {
  if (!PachRead(Unpack(pack), kids)) return false;
  for (const auto& k : kids)
    if (k.id == 0) return JboyRead(Unpack(k.data), model);
  return false;
}
}  // namespace

bool DeskFromFile(const Bytes& stock, const Bytes& plain, const DeskShape& s, Bytes& pack, std::vector<std::string>* warnings, std::string* err) {
  auto fail = [&](const std::string& why) {
    if (err) *err = why;
    return false;
  };
  // the file's meshes on the game's pack, fitted by the longest side, all on the root: the Weapons page's way
  WeaponShape ws;
  ws.file = s.file, ws.fit = true, ws.obj_unit_meters = s.obj_unit_meters;
  // (its pictures no bigger than the game's own desk's: the weapons share one piece of memory. One step larger only
  // when the whole pack then stays near the game's own size - Main, 28 Dec 2026)
  int game_max = 0;
  for (const auto& t : WeaponTextures(stock))
    if (DdsInfo i; DdsInfoOf(t.data, i)) game_max = std::max({game_max, i.w, i.h});
  if (game_max <= 0) game_max = 256;
  const size_t game_size = Unpack(stock).size();
  WeaponReport rep;
  Bytes rigid;
  ws.picture_max = game_max * 2;
  if (!MakeWeapon(stock, plain, ws, rigid, rep, err)) return false;
  if (Unpack(rigid).size() > game_size + game_size / 8) {
    ws.picture_max = game_max;
    rep = WeaponReport();
    if (!MakeWeapon(stock, plain, ws, rigid, rep, err)) return false;
  }
  if (warnings) *warnings = rep.warnings;
  std::vector<PachEntry> kids, game_kids;
  Model model, game;
  if (!DeskParts(rigid, kids, model) || !DeskParts(stock, game_kids, game)) return fail("the model made can't be read back");
  // the game's vertices with their bones (one influence each, a slot of the mesh's palette), and its box
  struct Point { float p[3]; int32_t node; };
  std::vector<Point> points;
  float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f}, mlo[3] = {1e9f, 1e9f, 1e9f}, mhi[3] = {-1e9f, -1e9f, -1e9f};
  std::vector<int32_t> palette;  // (the bones the game's meshes use, as node + 1: never the root)
  for (const Mesh& m : game.meshes)
    for (size_t k = 0; k < m.verts.size(); ++k) {
      const uint8_t slot = m.weights.empty() || k >= m.weights[0].size() ? 0 : m.weights[0][k].bones[0];
      const int32_t node = slot < m.palette.size() ? m.palette[slot] : 1;
      points.push_back({{m.verts[k].pos[0], m.verts[k].pos[1], m.verts[k].pos[2]}, node});
      if (std::find(palette.begin(), palette.end(), node) == palette.end()) palette.push_back(node);
      for (int i = 0; i < 3; ++i) lo[i] = std::min(lo[i], m.verts[k].pos[i]), hi[i] = std::max(hi[i], m.verts[k].pos[i]);
    }
  if (points.empty() || palette.empty() || palette.size() > 20) return fail("the game's own model has no bones to go by");
  std::sort(palette.begin(), palette.end());
  for (const Mesh& m : model.meshes)
    for (const Vertex& v : m.verts)
      for (int i = 0; i < 3; ++i) mlo[i] = std::min(mlo[i], v.pos[i]), mhi[i] = std::max(mhi[i], v.pos[i]);
  for (Mesh& m : model.meshes) {
    if (s.stretch)  // (as wide, high and deep as the game's, about the same middle)
      for (Vertex& v : m.verts)
        for (int i = 0; i < 3; ++i)
          if (mhi[i] - mlo[i] > 1e-4f) v.pos[i] = lo[i] + (v.pos[i] - mlo[i]) * (hi[i] - lo[i]) / (mhi[i] - mlo[i]);
    m.palette = palette;
    std::vector<Weight> block(m.verts.size());
    for (size_t k = 0; k < m.verts.size(); ++k) {
      float best = 1e30f;
      int32_t node = palette[0];
      for (const Point& p : points) {
        const float dx = p.p[0] - m.verts[k].pos[0], dy = p.p[1] - m.verts[k].pos[1], dz = p.p[2] - m.verts[k].pos[2];
        if (const float d = dx * dx + dy * dy + dz * dz; d < best) best = d, node = p.node;
      }
      const uint8_t slot = uint8_t(std::find(palette.begin(), palette.end(), node) - palette.begin());
      block[k] = Weight{{slot, 255, 255, 255}, 1.0f};
    }
    m.weights.assign(1, std::move(block));
  }
  // (more detail than the game's own by half: cut to that - the weapons share one piece of memory, and a desk much
  // bigger than the game's is left out for the game's own when a match is full)
  if (s.reduce) {
    size_t before = 0;
    for (const Mesh& m : model.meshes) before += m.verts.size();
    const size_t target = points.size() + points.size() / 2;
    if (before > target) {
      const size_t after = ReduceModel(model, target);
      if (warnings && after < before) warnings->push_back("Detail reduced: " + std::to_string(before) + " vertices to " + std::to_string(after) + " (the game's own has " + std::to_string(points.size()) + ").");
    }
  }
  // (a very simple model - a box has no vertices in the middle of its top - gives a piece nothing: said, not refused)
  if (warnings) {
    std::string none;
    for (const int32_t node : palette) {
      bool used = false;
      for (const Mesh& m : model.meshes)
        for (const Weight& w : m.weights[0]) used = used || m.palette[w.bones[0]] == node;
      if (!used && node >= 1 && size_t(node - 1) < model.nodes.size()) none += (none.empty() ? "" : ", ") + model.nodes[size_t(node - 1)].name;
    }
    if (!none.empty())
      warnings->push_back("Your model is very simple: when it breaks, " + std::to_string(std::count(none.begin(), none.end(), ',') + 1) +
                          " of its pieces show nothing (" + none + "). A model with more detail on every side breaks into all its pieces.");
  }
  const Bytes jboy = JboyWrite(model);
  // (its pictures together no bigger than the game's own desk's pictures: the biggest halved until they are - a limit
  // by a picture's side alone let a cover through with 394 KB of pictures against the game's 224 KB)
  size_t game_pictures = 0;
  for (const auto& k : game_kids)
    if (k.id == 10) game_pictures = Unpack(k.data).size();
  Bytes pictures;
  for (const auto& k : kids)
    if (k.id == 10) pictures = Unpack(k.data);
  std::vector<BundleTexture> tex;
  if (game_pictures && pictures.size() > game_pictures && BundleRead(pictures, tex)) {
    int cut = 0;
    while (cut < 64) {
      size_t all = 0, big = 0;
      for (size_t i = 0; i < tex.size(); ++i) {
        all += tex[i].data.size();
        if (tex[i].data.size() > tex[big].data.size()) big = i;
      }
      DdsInfo info;
      Image img;
      if (tex.empty() || all <= game_pictures || !DdsInfoOf(tex[big].data, info) || std::max(info.w, info.h) <= 32 || !DdsDecode(tex[big].data, img)) break;
      tex[big].data = DdsEncode(Resize(img, std::max(4, info.w / 2), std::max(4, info.h / 2)), info.format == DxtFormat::kUnknown ? DxtFormat::kDxt5 : info.format, info.mips > 1);
      ++cut;
    }
    if (cut) {
      pictures = BundleWrite(tex);
      if (warnings) warnings->push_back("Its pictures were made smaller to take no more room than the game's own (" + std::to_string(cut) + " halvings).");
    }
  }
  for (auto& k : kids) {
    if (k.id == 0) k.data = jboy;
    if (k.id == 10 && !tex.empty()) k.data = pictures;
  }
  pack = BpeEncode(PachWrite(kids));
  return true;
}

bool DeskPackOk(const Bytes& pack, const Bytes& stock, std::string* why) {
  auto fail = [&](const char* w) {
    if (why) *why = w;
    return false;
  };
  std::vector<PachEntry> kids, game;
  Model model, own;
  if (!DeskParts(stock, game, own)) return fail("the game's own can't be read");
  if (!DeskParts(pack, kids, model)) return fail("it is not a weapon pack with a model that can be read");
  if (model.nodes.size() != own.nodes.size()) return fail("its model doesn't have the game's bones");
  for (size_t i = 0; i < own.nodes.size(); ++i)
    if (model.nodes[i].name != own.nodes[i].name || model.nodes[i].parent != own.nodes[i].parent) return fail("its model's bones aren't the game's, in the game's order");
  for (const auto& g : game) {
    const PachEntry* mine = nullptr;
    for (const auto& k : kids)
      if (k.id == g.id) mine = &k;
    if (!mine) return fail("a part the game's own has is missing");
    if (g.id != 0 && g.id != 10 && Unpack(mine->data) != Unpack(g.data)) return fail("a part that must stay the game's was changed");
  }
  return true;
}

size_t DeskPackSize(const Bytes& pack) { return Unpack(pack).size(); }

}  // namespace svrfmt
