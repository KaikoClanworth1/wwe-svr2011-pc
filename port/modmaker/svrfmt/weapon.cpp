#include "weapon.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <numeric>

#include "arena.h"
#include "model_objects.h"

namespace svrfmt {

namespace {

// bgEtc.pac's STG/WPON: the weapon packs by id (and tables from 40000 on).
bool ReadWpon(const std::string& bg_etc, std::vector<PachEntry>& kids, std::string* err) {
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

constexpr uint32_t kModel = 0, kTextures = 0xA;
constexpr float kPi = 3.14159265f;

bool PackParts(const Bytes& pack, std::vector<PachEntry>& kids, Model& model, std::vector<BundleTexture>& tex) {
  if (!PachRead(Unpack(pack), kids)) return false;
  bool have = false;
  for (const auto& k : kids) {
    if (k.id == kModel) have = JboyRead(Unpack(k.data), model);
    if (k.id == kTextures) BundleRead(Unpack(k.data), tex);
  }
  return have;
}

struct Box {
  float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
  void Add(const Mesh& s) {
    for (const auto& v : s.verts)
      for (int k = 0; k < 3; ++k) lo[k] = std::min(lo[k], v.pos[k]), hi[k] = std::max(hi[k], v.pos[k]);
  }
  float Size(int k) const { return std::max(0.0f, hi[k] - lo[k]); }
  float Mid(int k) const { return (hi[k] + lo[k]) / 2; }
  float Longest() const { return std::max({Size(0), Size(1), Size(2)}); }
};

using M3 = std::array<std::array<float, 3>, 3>;
M3 Mul(const M3& a, const M3& b) {
  M3 r{};
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j)
      for (int k = 0; k < 3; ++k) r[i][j] += a[i][k] * b[k][j];
  return r;
}
M3 Turn(int axis, float degrees) {
  const float c = std::cos(degrees * kPi / 180), s = std::sin(degrees * kPi / 180);
  const int a = (axis + 1) % 3, b = (axis + 2) % 3;
  M3 r{};
  r[axis][axis] = 1, r[a][a] = c, r[b][b] = c, r[a][b] = -s, r[b][a] = s;
  return r;
}

// The turn that lays `from`'s longest side along `to`'s, the middle one along the middle one (never mirrored).
M3 FitTurn(const Box& from, const Box& to) {
  std::array<int, 3> f = {0, 1, 2}, t = {0, 1, 2};
  std::stable_sort(f.begin(), f.end(), [&](int a, int b) { return from.Size(a) > from.Size(b); });
  std::stable_sort(t.begin(), t.end(), [&](int a, int b) { return to.Size(a) > to.Size(b); });
  M3 r{};
  for (int i = 0; i < 3; ++i) r[t[i]][f[i]] = 1;
  const float det = r[0][0] * (r[1][1] * r[2][2] - r[1][2] * r[2][1]) - r[0][1] * (r[1][0] * r[2][2] - r[1][2] * r[2][0]) +
                    r[0][2] * (r[1][0] * r[2][1] - r[1][1] * r[2][0]);
  if (det < 0) r[t[2]][f[2]] = -1;
  return r;
}

size_t TriangleCount(const Model& m) {
  size_t n = 0;
  for (const auto& s : m.meshes)
    for (const auto& st : s.strips) n += StripToTriangles(st.indices).size();
  return n;
}

Bytes EncodePicture(const Image& img) {
  bool alpha = false;
  for (size_t i = 3; i < img.rgba.size() && !alpha; i += 4) alpha = img.rgba[i] < 250;
  return DdsEncode(img, alpha ? DxtFormat::kDxt5 : DxtFormat::kDxt1);
}

Image Flat(uint8_t r, uint8_t g, uint8_t b) {
  Image i;
  i.w = i.h = 8;
  for (int k = 0; k < 64; ++k) i.rgba.insert(i.rgba.end(), {r, g, b, 255});
  return i;
}

int PowerOfTwo(int v, int most) {
  int p = 4;
  while (p < v && p < most) p <<= 1;
  return p;
}

// Halves the biggest texture. false when none is over `least`.
bool HalveBiggest(std::vector<BundleTexture>& tex, int least, std::vector<std::string>& shrunk) {
  BundleTexture* big = nullptr;
  for (auto& t : tex) {
    DdsInfo i;
    if (DdsInfoOf(t.data, i) && std::max(i.w, i.h) > least && (!big || t.data.size() > big->data.size())) big = &t;
  }
  Image img;
  if (!big || !DdsDecode(big->data, img)) return false;
  big->data = EncodePicture(Resize(img, std::max(4, img.w / 2), std::max(4, img.h / 2)));
  if (std::find(shrunk.begin(), shrunk.end(), big->name) == shrunk.end()) shrunk.push_back(big->name);
  return true;
}

}  // namespace

std::vector<BundleTexture> WeaponTextures(const Bytes& pack) {
  std::vector<PachEntry> kids;
  std::vector<BundleTexture> tex;
  if (PachRead(Unpack(pack), kids))
    for (const auto& k : kids)
      if (k.id == kTextures) BundleRead(Unpack(k.data), tex);
  return tex;
}

bool MakeWeapon(const Bytes& from, const Bytes& plain, const WeaponShape& s, Bytes& pack, WeaponReport& rep, std::string* err) {
  auto fail = [&](const std::string& why) {
    if (err) *err = why;
    return false;
  };
  std::vector<PachEntry> kids;
  Model model;
  std::vector<BundleTexture> tex;
  if (!PackParts(from, kids, model, tex)) return fail("the weapon it is made from can't be read");
  if (s.file.empty() && s.pictures.empty() && !s.picture_max) {  // (as it is, byte for byte)
    rep.verts = 0, rep.meshes = model.meshes.size(), rep.triangles = TriangleCount(model);
    for (const auto& m : model.meshes) rep.verts += m.verts.size();
    rep.kb = WeaponKb(Unpack(from));
    pack = from;
    return true;
  }
  if (!s.file.empty()) {
    std::vector<PachEntry> plain_kids;
    std::vector<BundleTexture> plain_tex;
    Arena a;
    a.models.resize(1);
    a.bundles.resize(1);
    if (!PackParts(plain, plain_kids, a.models[0].model, plain_tex)) return fail("the game's drink cup (its material) can't be read");
    AddOptions opt;
    opt.obj_unit_meters = s.obj_unit_meters;
    AddReport add;
    if (!AddObjectFile(a, 0, s.file, opt, add)) return fail(add.errors.empty() ? "the 3D file can't be read" : add.errors[0]);
    rep.warnings = add.warnings, rep.files = add.picture_files;
    Model& host = a.models[0].model;
    std::vector<Mesh> meshes(host.meshes.begin() + add.first_mesh, host.meshes.end());
    Box stock, mine;
    for (const auto& m : model.meshes) stock.Add(m);
    for (const auto& m : meshes) mine.Add(m);
    if (mine.Longest() <= 1e-4f) return fail("the 3D file's model has no size");
    M3 turn = s.fit ? FitTurn(mine, stock) : M3{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
    for (int k = 0; k < 3; ++k) turn = Mul(Turn(k, s.turn[k]), turn);
    const float scale = (s.fit ? stock.Longest() / mine.Longest() : 1.0f) * (s.size > 0 ? s.size : 1.0f);
    const float out = s.about_origin && s.size > 0 ? s.size : 1.0f;  // (how far its middle is from the hand)
    const float to[3] = {(s.fit ? stock.Mid(0) * out : mine.Mid(0)) + s.move[0] / 10, (s.fit ? stock.Mid(1) * out : mine.Mid(1)) - s.move[1] / 10,
                         (s.fit ? stock.Mid(2) * out : mine.Mid(2)) + s.move[2] / 10};
    std::vector<std::string> names;
    for (auto& m : meshes) {
      for (auto& v : m.verts) {
        float p[3] = {}, n[3] = {};
        for (int i = 0; i < 3; ++i)
          for (int j = 0; j < 3; ++j) p[i] += turn[i][j] * (v.pos[j] - mine.Mid(j)), n[i] += turn[i][j] * v.normal[j];
        for (int i = 0; i < 3; ++i) v.pos[i] = p[i] * scale + to[i], v.normal[i] = n[i];
      }
      m.palette = {1};  // (node index + 1: the root; the stock weapon's other bones stay for its break data)
      const int slot = DiffuseSlot(m);
      const std::string name = slot >= 0 && slot < int(host.textures.size()) && a.FindTexture(host.textures[size_t(slot)]) ? host.textures[size_t(slot)] : "plain";
      size_t at = size_t(std::find(names.begin(), names.end(), name) - names.begin());
      if (at == names.size()) names.push_back(name);
      SetDiffuseSlot(m, int(at));
      Bound(m);
    }
    tex.clear();
    for (const auto& n : names) {
      if (const BundleTexture* t = a.FindTexture(n)) tex.push_back(*t);
      else tex.push_back({n, "dds", EncodePicture(Flat(200, 200, 200))});
    }
    model.textures = names;
    model.meshes = std::move(meshes);
    // (the root's sphere holds the whole model: the game leaves out what is outside it)
    if (!model.nodes.empty()) {
      Box all;
      for (const auto& m : model.meshes) all.Add(m);
      float* sp = model.nodes[0].sphere;
      for (int k = 0; k < 3; ++k) sp[k] = all.Mid(k);
      sp[3] = std::sqrt(all.Size(0) * all.Size(0) + all.Size(1) * all.Size(1) + all.Size(2) * all.Size(2)) / 2;
    }
  }
  for (auto& t : tex) {
    const auto p = s.pictures.find(t.name);
    if (p == s.pictures.end() || p->second.w <= 0 || p->second.h <= 0) continue;
    DdsInfo was;
    int w = PowerOfTwo(p->second.w, 512), h = PowerOfTwo(p->second.h, 512);
    if (s.file.empty() && DdsInfoOf(t.data, was)) w = was.w, h = was.h;  // (a stock model's: the size it had)
    t.data = EncodePicture(Resize(p->second, w, h));
  }
  if (s.picture_max)
    for (auto& t : tex) {
      DdsInfo i;
      Image img;
      if (!DdsInfoOf(t.data, i) || std::max(i.w, i.h) <= s.picture_max || !DdsDecode(t.data, img)) continue;
      const int by = std::max(i.w, i.h) / s.picture_max;
      t.data = EncodePicture(Resize(img, std::max(4, i.w / by), std::max(4, i.h / by)));
    }
  // (the chair's other two looks, 0x28 / 0x29, would show the stock pictures; no other weapon has them)
  kids.erase(std::remove_if(kids.begin(), kids.end(), [](const PachEntry& k) { return k.id == 0x28 || k.id == 0x29; }), kids.end());
  const Bytes jboy = JboyWrite(model);
  auto write = [&] {
    for (auto& k : kids) {
      if (k.id == kModel) k.data = jboy;
      // (the weapon's damaged and broken models - the guitar's 0x1 and 0x2; the loader (sub_8227DD80) reads both for
      // every weapon: a model from a file would turn into the game's own weapon, in the file's pictures, as it takes
      // hits. They get the file's model too, so it goes on looking like itself. Read in the files and the loader, not
      // seen in a game. The size below counts all three.)
      if (!s.file.empty() && (k.id == 1 || k.id == 2)) k.data = jboy;
      if (k.id == kTextures) k.data = BundleWrite(tex);
    }
    return PachWrite(kids);
  };
  Bytes raw = write();
  while (WeaponKb(raw) > kWeaponWarnKb && HalveBiggest(tex, 256, rep.shrunk)) raw = write();
  while (WeaponKb(raw) > kWeaponMaxKb && HalveBiggest(tex, 32, rep.shrunk)) raw = write();
  if (const char* why = BadWeaponModel(raw)) return fail(std::string("the model made ") + why);
  rep.kb = WeaponKb(raw);
  rep.meshes = model.meshes.size(), rep.triangles = TriangleCount(model), rep.verts = 0;
  for (const auto& m : model.meshes) rep.verts += m.verts.size();
  pack = BpeEncode(raw);
  return true;
}

namespace {

// Three rings round a sphere, as thin bands seen from both sides.
void AddRings(Mesh& s, const std::array<float, 4>& at, std::vector<std::array<uint16_t, 3>>& tris) {
  constexpr int kSteps = 32;
  for (int axis = 0; axis < 3; ++axis)
    for (int band = 0; band < 2; ++band) {  // (a flat one and an upright one: one of them faces the eye)
      const uint16_t first = uint16_t(s.verts.size());
      for (int i = 0; i < kSteps; ++i)
        for (int side = -1; side <= 1; side += 2) {
          const float a = 2 * kPi * float(i) / kSteps, r = at[3] + (band ? 0 : side * 0.04f);
          float p[3];
          p[axis] = band ? side * 0.04f : 0;
          p[(axis + 1) % 3] = std::cos(a) * r;
          p[(axis + 2) % 3] = std::sin(a) * r;
          Vertex v{};
          for (int k = 0; k < 3; ++k) v.pos[k] = at[size_t(k)] + p[k];
          v.normal[1] = -1;
          v.color = 0xFFFFFFFF;
          s.verts.push_back(v);
          s.uvs.push_back({0.5f, 0.5f});
        }
      for (int i = 0; i < kSteps; ++i) {
        const uint16_t a = uint16_t(first + i * 2), b = uint16_t(a + 1), c = uint16_t(first + (i + 1) % kSteps * 2), d = uint16_t(c + 1);
        for (const std::array<uint16_t, 3>& t : {std::array<uint16_t, 3>{a, b, c}, {b, d, c}, {a, c, b}, {b, c, d}}) tris.push_back(t);
      }
    }
}

}  // namespace

bool WeaponScene(const Bytes& pack, const Bytes* stock, const std::vector<std::array<float, 4>>& spheres, const Bytes& plain,
                 Arena& scene, float centre[3], float& reach) {
  scene = Arena();
  scene.bundles.resize(1);
  Box all, mine;
  auto add = [&](const Bytes& from, const char* prefix, float dx, float dz) {
    std::vector<PachEntry> kids;
    std::vector<BundleTexture> tex;
    ArenaModel m;
    if (!PackParts(from, kids, m.model, tex)) return false;
    m.id = 0x3000 + uint32_t(scene.models.size()), m.added = true;
    m.model.name = prefix;
    for (auto& t : m.model.textures) t = prefix + t;  // (two weapons may have textures of one name)
    for (auto& t : tex) t.name = prefix + t.name, scene.bundles[0].textures.push_back(t);
    for (auto& s : m.model.meshes) {
      for (auto& v : s.verts) v.pos[0] += dx, v.pos[2] += dz;
      all.Add(s);
    }
    scene.models.push_back(std::move(m));
    return true;
  };
  if (!add(pack, "mine_", 0, 0)) return false;
  mine = all;
  if (stock) {  // (beside it, across the shorter of the two level sides)
    std::vector<PachEntry> kids;
    std::vector<BundleTexture> tex;
    Model m;
    Box b;
    if (PackParts(*stock, kids, m, tex))
      for (const auto& s : m.meshes) b.Add(s);
    const int axis = b.Size(0) <= b.Size(2) ? 0 : 2;
    const float by = mine.hi[axis] - b.lo[axis] + std::max(1.5f, b.Longest() * 0.15f);
    add(*stock, "game_", axis == 0 ? by : 0, axis == 2 ? by : 0);
  }
  std::vector<PachEntry> kids;
  std::vector<BundleTexture> tex;
  ArenaModel rings;
  if (!spheres.empty() && PackParts(plain, kids, rings.model, tex) && !rings.model.meshes.empty()) {
    Mesh s = rings.model.meshes[0];
    s.verts.clear(), s.uvs.clear();
    std::vector<std::array<uint16_t, 3>> tris;
    for (const auto& at : spheres) AddRings(s, at, tris);
    s.weights.assign(1, std::vector<Weight>(s.verts.size(), Weight{{0, 0, 0, 0}, 1.f}));
    s.strips.assign(1, Strip{6, TrianglesToStrip(tris)});
    SetDiffuseSlot(s, 0);
    rings.id = 0x3100, rings.added = true;
    rings.model.name = "hit_spheres";
    rings.model.textures = {"hit_spheres"};
    rings.model.meshes = {s};
    scene.bundles[0].textures.push_back({"hit_spheres", "dds", EncodePicture(Flat(255, 70, 40))});
    all.Add(s);
    scene.models.push_back(std::move(rings));
  }
  for (int k = 0; k < 3; ++k) centre[k] = all.Mid(k);
  reach = std::max(1.0f, all.Longest());
  return true;
}

bool StockWeapons(const std::string& bg_etc, std::vector<StockWeapon>& out, std::string* err) {
  std::vector<PachEntry> kids;
  out.clear();
  if (!ReadWpon(bg_etc, kids, err)) return false;
  Bytes table;  // (the settings: src/weapon_mods.cpp says what is in a record)
  for (const auto& k : kids)
    if (k.id == 0x9C41) table = Unpack(k.data);
  for (const ActsLike& a : kActsLike)
    for (const auto& k : kids) {
      if (k.id != uint32_t(a.id)) continue;
      const Bytes pack = Unpack(k.data);
      if (!IsPach(pack) || BadWeaponModel(pack)) continue;
      StockWeapon w{a.id, a.name, WeaponKb(pack), k.data};
      std::vector<PachEntry> parts;
      std::vector<BundleTexture> tex;
      Model model;
      Box box;
      if (PackParts(k.data, parts, model, tex))
        for (const auto& m : model.meshes) box.Add(m);
      for (int i = 1; i < 3; ++i)
        if (box.Size(i) > box.Size(w.axis)) w.axis = i;
      for (size_t at = 0x40; at + 0x68 <= table.size(); at += 0x68) {
        const uint8_t* r = &table[at];
        if (int(r[0] | r[1] << 8) != a.id * 10) continue;  // (two of them: the last, as the game's mods take it)
        w.grip = r[2] | r[3] << 8, w.hits = r[4] | r[5] << 8, w.damage = LeF(r + 8), w.weight = r[6] | r[7] << 8;
        w.spheres.clear();
        for (int i = 0; i < 5; ++i) {
          const uint8_t* p = r + 0xC + i * 16;
          if (LeF(p + 12) > 0) w.spheres.push_back({LeF(p), LeF(p + 4), LeF(p + 8), LeF(p + 12)});
        }
      }
      out.push_back(std::move(w));
    }
  if (out.empty() && err) *err = "none of the game's weapons could be read";
  return !out.empty();
}

std::set<int> MotionGrips(const Bytes& entry) {
  std::set<int> grips;
  std::vector<PachEntry> kids;
  if (!PachRead(Unpack(entry), kids)) return grips;
  for (const auto& k : kids) {
    const Bytes b = Unpack(k.data);
    if (b.size() < 0x114 || std::memcmp(b.data(), "YMKs", 4)) continue;
    // (the bank's directory: a count, then 16 bytes a motion - y (whose track), x (the grip), u16 id, ...)
    const size_t n = size_t(b[0x110]) | size_t(b[0x111]) << 8 | size_t(b[0x112]) << 16 | size_t(b[0x113]) << 24;
    for (size_t i = 0; i < n && 0x114 + (i + 1) * 16 <= b.size(); ++i) {
      const uint8_t* e = &b[0x114 + i * 16];
      if ((e[2] | e[3] << 8) == 15080 && e[0] == 0) grips.insert(e[1]);
    }
  }
  return grips;
}

std::string WeaponManifest(const WeaponInfo& w) {
  std::string s = "type=weapon\nid=" + w.id + "\nname=" + w.name + "\nauthor=" + w.author + "\nversion=" + w.version +
                  "\nneeds=2.3.0\nlike=" + std::to_string(w.like) + "\n";
  if (w.break_hits >= 0) s += "break_hits=" + std::to_string(w.break_hits) + "\n";
  if (w.sounds > 0) s += "sounds=" + std::to_string(w.sounds) + "\n";
  if (w.extreme != w.backstage) s += w.extreme ? "pool=extreme\n" : "pool=backstage\n";
  if (w.stock) s += "source=stock\n";
  return s;
}

bool WriteWeaponMod(const std::string& dir, const WeaponInfo& w, const Bytes& pack, std::string* err) {
  auto fail = [&](const std::string& why) {
    if (err) *err = why;
    return false;
  };
  if (w.id.empty() || w.name.empty()) return fail("the weapon has no name");
  if (!ActsLikeName(w.like)) return fail("it acts like none of the game's weapons");
  if (!w.extreme && !w.backstage) return fail("it is in no match");
  const Bytes raw = Unpack(pack);
  if (const char* why = BadWeaponModel(raw)) return fail(std::string("its model ") + why);
  if (const int kb = WeaponKb(raw); kb > kWeaponMaxKb)
    return fail("it takes " + std::to_string(kb) + " KB, and " + std::to_string(kWeaponMaxKb) + " KB is the most for one weapon");
  std::error_code ec;
  std::filesystem::create_directories(std::filesystem::u8path(dir), ec);
  const std::string m = WeaponManifest(w);
  if (!WriteFile(dir + "/weapon.pac", pack) || !WriteFile(dir + "/manifest.txt", Bytes(m.begin(), m.end())))
    return fail("its files can't be written to " + dir);
  return true;
}

}  // namespace svrfmt
