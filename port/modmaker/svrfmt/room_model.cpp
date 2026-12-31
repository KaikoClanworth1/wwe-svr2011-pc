#include "room_model.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <mutex>
#include <sstream>

#include "pac.h"
#include "png.h"
#include "ufbx.h"
#include "weapon.h"

namespace svrfmt {

namespace fs = std::filesystem;

namespace {

constexpr float kPi = 3.14159265f;

std::string U8(const fs::path& p) { const auto u = p.u8string(); return std::string(u.begin(), u.end()); }

int AddPicture(RoomModel& m, const Image& img, const std::string& name) {
  const auto pot = [](int v) { int p = 4; while (p < v && p < 512) p <<= 1; return p; };
  bool soft = false;
  for (size_t i = 3; i < img.rgba.size() && !soft; i += 4) soft = img.rgba[i] < 250;
  const Image* use = &img;
  Image small;
  if (pot(img.w) != img.w || pot(img.h) != img.h) small = Resize(img, pot(img.w), pot(img.h)), use = &small;
  m.pictures.push_back({name, "dds", DdsEncode(*use, soft ? DxtFormat::kDxt5 : DxtFormat::kDxt1)});
  m.soft.push_back(soft);
  return int(m.pictures.size()) - 1;
}

// ---- a 3D file

struct Corner {
  Vertex v;
  std::array<float, 2> uv;
  bool operator<(const Corner& o) const { return std::memcmp(this, &o, sizeof *this) < 0; }
};
// Triangles of one look, cut into parts of at most 65,000 points.
struct Builder {
  RoomModel& m;
  std::map<int, std::pair<int, std::map<Corner, uint16_t>>> open;  // look -> its part, the points in it
  void Tri(int look, int picture, const Corner c[3]) {
    auto it = open.find(look);
    if (it == open.end() || m.parts[size_t(it->second.first)].verts.size() > 64900) {
      m.parts.emplace_back();
      m.parts.back().picture = picture;
      it = open.insert_or_assign(look, std::make_pair(int(m.parts.size()) - 1, std::map<Corner, uint16_t>())).first;
    }
    RoomModel::Part& p = m.parts[size_t(it->second.first)];
    std::array<uint16_t, 3> t;
    for (int k = 0; k < 3; ++k) {
      const auto [at, fresh] = it->second.second.emplace(c[k], uint16_t(p.verts.size()));
      if (fresh) p.verts.push_back(c[k].v), p.uvs.push_back(c[k].uv);
      t[size_t(k)] = at->second;
    }
    if (t[0] != t[1] && t[1] != t[2] && t[0] != t[2]) p.tris.push_back(t);
  }
};

bool FilePicture(const ufbx_texture* t, const fs::path& dir, Image& out) {
  if (t->content.size && LoadImageMemory(static_cast<const uint8_t*>(t->content.data), t->content.size, out)) return true;
  std::error_code ec;
  for (const ufbx_string& s : {t->absolute_filename, t->filename, t->relative_filename}) {
    if (!s.length) continue;
    const fs::path p = fs::u8path(std::string(s.data, s.length));
    for (const fs::path& f : {p, dir / p, dir / p.filename(), dir / "textures" / p.filename(), dir / "Textures" / p.filename()})
      if (fs::is_regular_file(f, ec) && LoadImageFile(U8(f), out)) return true;
    for (const char* e : {".png", ".jpg", ".jpeg", ".tga", ".bmp"})
      for (const fs::path& d : {dir, dir / "textures"}) {
        fs::path f = d / p.stem();
        f += e;
        if (fs::is_regular_file(f, ec) && LoadImageFile(U8(f), out)) return true;
      }
  }
  return false;
}

bool FromFile(const std::string& path, int tip, RoomModel& m, std::string* error) {
  ufbx_load_opts lo = {};
  lo.target_axes = ufbx_axes_right_handed_y_up;
  lo.target_unit_meters = 0.1f;
  lo.obj_unit_meters = 1.0f;
  lo.space_conversion = UFBX_SPACE_CONVERSION_MODIFY_GEOMETRY;
  lo.obj_search_mtl_by_filename = lo.load_external_files = lo.ignore_missing_external_files = lo.generate_missing_normals = true;
  ufbx_error err;
  ufbx_scene* scene = ufbx_load_file(path.c_str(), &lo, &err);
  if (!scene) {
    char buf[512];
    ufbx_format_error(buf, sizeof buf, &err);
    return *error = U8(fs::u8path(path).filename()) + " can't be opened as a 3D model: " + buf, false;
  }
  const fs::path dir = fs::u8path(path).parent_path();
  Builder b{m, {}};
  struct Look { int id, picture; float rgb[3]; };
  std::map<const ufbx_material*, Look> looks;
  std::vector<std::string> lost;
  for (const ufbx_node* node : scene->nodes) {
    const ufbx_mesh* mesh = node->mesh;
    if (!mesh || !node->visible) continue;
    const ufbx_matrix nm = ufbx_matrix_for_normals(&node->geometry_to_world);
    std::vector<uint32_t> tri(mesh->max_face_triangles * 3);
    for (size_t fi = 0; fi < mesh->faces.count; ++fi) {
      const uint32_t slot = mesh->face_material.count ? mesh->face_material.data[fi] : 0;
      const ufbx_material* mat = slot < node->materials.count ? node->materials.data[slot] : slot < mesh->materials.count ? mesh->materials.data[slot] : nullptr;
      auto it = looks.find(mat);
      if (it == looks.end()) {
        Look l{int(looks.size()), -1, {1, 1, 1}};
        if (mat) {
          const ufbx_texture* t = mat->fbx.diffuse_color.texture ? mat->fbx.diffuse_color.texture : mat->pbr.base_color.texture;
          Image img;
          if (t && FilePicture(t, dir, img)) l.picture = AddPicture(m, img, "p" + std::to_string(m.pictures.size()));
          else if (t) lost.push_back(std::string(mat->name.data, mat->name.length));
          if (l.picture < 0) {  // (a plain colour; the file's are linear)
            const auto& c = mat->fbx.diffuse_color.has_value ? mat->fbx.diffuse_color : mat->pbr.base_color;
            if (c.has_value) {
              const float v[3] = {float(c.value_vec3.x), float(c.value_vec3.y), float(c.value_vec3.z)};
              for (int k = 0; k < 3; ++k) l.rgb[k] = std::pow(std::clamp(v[k], 0.0f, 1.0f), 1 / 2.2f);
            }
          }
        }
        it = looks.emplace(mat, l).first;
      }
      const Look& l = it->second;
      const uint32_t n = ufbx_triangulate_face(tri.data(), tri.size(), mesh, mesh->faces.data[fi]);
      for (uint32_t t = 0; t < n; ++t) {
        Corner c[3];
        for (int k = 0; k < 3; ++k) {
          const uint32_t ix = tri[t * 3 + uint32_t(k)];
          std::memset(&c[k], 0, sizeof c[k]);
          const ufbx_vec3 p = ufbx_transform_position(&node->geometry_to_world, ufbx_get_vertex_vec3(&mesh->vertex_position, ix));
          ufbx_vec3 q = {0, 1, 0};
          if (mesh->vertex_normal.exists) q = ufbx_vec3_normalize(ufbx_transform_direction(&nm, ufbx_get_vertex_vec3(&mesh->vertex_normal, ix)));
          float a[2][3] = {{float(p.x), float(p.y), float(p.z)}, {float(q.x), float(q.y), float(q.z)}};
          for (auto& w : a)
            for (int e = 0; e < (tip & 3); ++e) { const float y = w[1]; w[1] = w[2], w[2] = -y; }
          // (y up -> the game's y down: a half turn about x)
          for (int e = 0; e < 3; ++e) c[k].v.pos[e] = e ? -a[0][e] : a[0][e], c[k].v.normal[e] = e ? -a[1][e] : a[1][e];
          if (mesh->vertex_uv.exists) {
            const ufbx_vec2 uv = ufbx_get_vertex_vec2(&mesh->vertex_uv, ix);
            c[k].uv = {float(uv.x), float(1.0 - uv.y)};
          }
          float rgb[3] = {l.rgb[0], l.rgb[1], l.rgb[2]};
          if (mesh->vertex_color.exists) {
            const ufbx_vec4 vc = ufbx_get_vertex_vec4(&mesh->vertex_color, ix);
            rgb[0] *= float(vc.x), rgb[1] *= float(vc.y), rgb[2] *= float(vc.z);
          }
          c[k].v.color = 0xFF000000u;
          for (int e = 0; e < 3; ++e) c[k].v.color |= uint32_t(std::clamp(rgb[e], 0.0f, 1.0f) * 255.0f + 0.5f) << (16 - 8 * e);
        }
        std::swap(c[1], c[2]);  // (the file's front faces go round the other way)
        b.Tri(l.id, l.picture, c);
      }
    }
  }
  ufbx_free_scene(scene);
  if (!lost.empty()) m.notes.push_back("Its picture for \"" + lost[0] + "\"" + (lost.size() > 1 ? " and others" : "") + " wasn't found. Put the pictures in the same folder as the model, or pick one below.");
  if (m.parts.empty()) return *error = U8(fs::u8path(path).filename()) + " has no 3D shape in it", false;
  return true;
}

// ---- from the game's models

// `glass`: all of it is see-through. Else only the meshes the game marks so (+0x88, 0x100): the others' pictures keep their
// shine where a see-through picture has its holes.
void FromJboy(const Model& j, const std::vector<BundleTexture>& tex, bool glass, RoomModel& m) {
  std::map<std::pair<int, bool>, int> pic;  // the model's slot -> ours
  for (const Mesh& s : j.meshes) {
    const int slot = DiffuseSlot(s);
    const std::string name = slot >= 0 && slot < int(j.textures.size()) ? j.textures[size_t(slot)] : "";
    if ( (name.size() > 4 && name.compare(name.size() - 4, 4, "_ref") == 0) || s.verts.empty()) continue;  // (a reflection over it)
    const bool soft = glass || (s.raw.size() >= 0x8C && (Be32(s.raw.data() + 0x88) & 0x100));
    const std::pair<int, bool> key = {slot, soft};
    if (!pic.count(key)) {
      pic[key] = -1;
      for (const auto& t : tex)
        if (std::equal(t.name.begin(), t.name.end(), name.begin(), name.end(), [](char a, char b) { return std::tolower(uint8_t(a)) == std::tolower(uint8_t(b)); })) {
          DdsInfo info;
          Bytes d = t.data;
          bool holes = DdsInfoOf(d, info) && info.format != DxtFormat::kDxt1;
          if (Image im; holes && !soft && DdsDecode(d, im)) {
            for (size_t q = 3; q < im.rgba.size(); q += 4) im.rgba[q] = 255;
            d = DdsEncode(im, DxtFormat::kDxt1), holes = false;
          }
          m.pictures.push_back({"p" + std::to_string(m.pictures.size()), "dds", std::move(d)});
          m.soft.push_back(holes);
          pic[key] = int(m.pictures.size()) - 1;
          break;
        }
    }
    RoomModel::Part p;
    p.picture = pic[key];
    p.verts = s.verts, p.uvs = s.uvs;
    p.uvs.resize(p.verts.size());
    for (auto& v : p.verts) v.color = 0xFFFFFFFFu;  // (their own is the light of the room they were made for)
    for (const auto& st : s.strips)
      for (const auto& t : StripToTriangles(st.indices))
        if (t[0] < p.verts.size() && t[1] < p.verts.size() && t[2] < p.verts.size()) p.tris.push_back(t);
    if (!p.tris.empty()) m.parts.push_back(std::move(p));
  }
}

bool FromGame(const std::string& game_pac, const std::string& package, const std::string& ids, RoomModel& m, std::string* error) {
  // (a package once read is kept: a palette of these asks for many)
  static std::string of;
  static std::map<std::string, std::pair<std::vector<PachEntry>, std::vector<BundleTexture>>> packs;
  const std::string gm = game_pac + "/gm.pac";
  if (of != gm) packs.clear(), of = gm;
  if (!packs.count(package)) {
    Bytes raw;
    Epac e;
    if (!ReadFile(gm, raw) || !EpacRead(raw, e)) return *error = "the game's gm.pac can't be read", false;
    for (const auto& g : e.groups)
      if (g.type == "GMGB")
        for (const auto& x : g.entries) {
          if (x.name != package) continue;
          std::vector<PachEntry> top, sub, kids;
          if (!PachRead(x.data, top) || top.empty() || !PachRead(Unpack(top[0].data), sub)) continue;
          for (const auto& s : sub)
            if (s.id == 4 && PachRead(Unpack(s.data), kids)) {
              auto& p = packs[x.name];
              for (auto& k : kids)
                if (k.id == 0) BundleRead(Unpack(k.data), p.second);
                else p.first.push_back(std::move(k));
            }
        }
  }
  const auto p = packs.find(package);
  if (p == packs.end()) return *error = "the game has no backstage objects " + package, false;
  std::istringstream in(ids);
  std::string one;
  while (std::getline(in, one, '+'))
    for (const auto& k : p->second.first)
      if (k.id == uint32_t(std::atoi(one.c_str()))) {
        Model j;
        if (JboyRead(Unpack(k.data), j)) FromJboy(j, p->second.second, j.name.rfind("Car_window", 0) == 0, m);
      }
  if (m.parts.empty()) return *error = "the game's object " + package + " " + ids + " can't be read", false;
  return true;
}

bool FromWeapon(const Bytes& pack, RoomModel& m) {
  std::vector<PachEntry> kids;
  if (!PachRead(Unpack(pack), kids)) return false;
  Model j;
  std::vector<BundleTexture> tex;
  bool have = false;
  for (const auto& k : kids) {
    if (k.id == 0) have = JboyRead(Unpack(k.data), j);
    if (k.id == 0xA) BundleRead(Unpack(k.data), tex);
  }
  if (have) FromJboy(j, tex, false, m);
  return !m.parts.empty();
}

// ---- made here, from the built-in looks

struct Maker {
  RoomModel& m;
  std::map<std::string, int> part;  // look -> part
  std::map<std::string, float> cover;

  RoomModel::Part& Of(const std::string& look) {
    if (const auto it = part.find(look); it != part.end()) return m.parts[size_t(it->second)];
    int pic = -1;
    float metres = 1;
    Image img;
    if (look == "grid") {  // (a wire fence)
      img.w = img.h = 128, img.rgba.assign(128 * 128 * 4, 0);
      for (int y = 0; y < 128; ++y)
        for (int x = 0; x < 128; ++x) {
          const bool wire = (x + y) % 32 < 5 || (x - y + 128) % 32 < 5;
          uint8_t* o = &img.rgba[(size_t(y) * 128 + size_t(x)) * 4];
          o[0] = 205, o[1] = 208, o[2] = 214, o[3] = wire ? 255 : 0;
        }
      metres = 0.5f;
    } else if (look == "poster") {
      img.w = 128, img.h = 192, img.rgba.assign(128 * 192 * 4, 255);
      for (int y = 0; y < 192; ++y)
        for (int x = 0; x < 128; ++x) {
          const bool edge = x < 6 || y < 6 || x > 121 || y > 185, star = std::hypot(float(x - 64), float(y - 80)) < 34;
          uint8_t* o = &img.rgba[(size_t(y) * 128 + size_t(x)) * 4];
          o[0] = edge ? 235 : star ? 240 : 170, o[1] = edge ? 235 : star ? 200 : 24, o[2] = edge ? 235 : star ? 60 : 34;
        }
      metres = 0;
    } else if (look != "plain") {
      RoomPicture(look, img, &metres);
    }
    if (img.w) pic = AddPicture(m, img, "p" + std::to_string(m.pictures.size()));
    part[look] = int(m.parts.size()), cover[look] = metres * 10;
    m.parts.emplace_back();
    m.parts.back().picture = pic;
    return m.parts.back();
  }
  // corners p, p+u, p+u+v, p+v; out: the side it is seen from
  void Panel(const std::string& look, std::array<float, 3> p, std::array<float, 3> u, std::array<float, 3> v, std::array<float, 3> out, uint32_t c) {
    RoomModel::Part& t = Of(look);
    const float k = cover[look];
    const auto len = [](const std::array<float, 3>& a) { return std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); };
    const uint16_t at = uint16_t(t.verts.size());
    for (int i = 0; i < 4; ++i) {
      const float a = i == 1 || i == 2 ? 1.0f : 0.0f, b = i > 1 ? 1.0f : 0.0f;
      Vertex x;
      for (int e = 0; e < 3; ++e) x.pos[e] = p[size_t(e)] + a * u[size_t(e)] + b * v[size_t(e)], x.normal[e] = out[size_t(e)];
      x.color = c;
      t.verts.push_back(x);
      t.uvs.push_back({k > 0 ? a * len(u) / k : a, k > 0 ? b * len(v) / k : b});
    }
    const float cr = (u[1] * v[2] - u[2] * v[1]) * out[0] + (u[2] * v[0] - u[0] * v[2]) * out[1] + (u[0] * v[1] - u[1] * v[0]) * out[2];
    const uint16_t q[4] = {at, uint16_t(at + 1), uint16_t(at + 2), uint16_t(at + 3)};
    if (cr > 0) t.tris.push_back({q[0], q[2], q[1]}), t.tris.push_back({q[0], q[3], q[2]});
    else t.tris.push_back({q[0], q[1], q[2]}), t.tris.push_back({q[0], q[2], q[3]});
  }
  // middle x, z, size (metres), its foot at `up`
  void Box(const std::string& look, float x, float up, float z, float w, float h, float d, uint32_t c = 0xFFFFFFFFu) {
    const float x0 = (x - w / 2) * 10, x1 = (x + w / 2) * 10, z0 = (z - d / 2) * 10, z1 = (z + d / 2) * 10, y0 = -(up + h) * 10, H = h * 10;
    Panel(look, {x0, y0, z0}, {x1 - x0, 0, 0}, {0, H, 0}, {0, 0, -1}, c), Panel(look, {x0, y0, z1}, {x1 - x0, 0, 0}, {0, H, 0}, {0, 0, 1}, c);
    Panel(look, {x0, y0, z0}, {0, 0, z1 - z0}, {0, H, 0}, {-1, 0, 0}, c), Panel(look, {x1, y0, z0}, {0, 0, z1 - z0}, {0, H, 0}, {1, 0, 0}, c);
    Panel(look, {x0, y0, z0}, {x1 - x0, 0, 0}, {0, 0, z1 - z0}, {0, -1, 0}, c), Panel(look, {x0, y0 + H, z0}, {x1 - x0, 0, 0}, {0, 0, z1 - z0}, {0, 1, 0}, c);
  }
  // an upright tube or cone
  void Round(const std::string& look, float x, float up, float z, float r0, float r1, float h, uint32_t c = 0xFFFFFFFFu, int n = 16) {
    for (int i = 0; i < n; ++i) {
      const float a = 2 * kPi * float(i) / float(n), b = 2 * kPi * float(i + 1) / float(n), m2 = (a + b) / 2;
      RoomModel::Part& t = Of(look);
      const float k = cover[look] > 0 ? cover[look] : 10;
      const uint16_t at = uint16_t(t.verts.size());
      const float arc = 2 * kPi * std::max(r0, r1) * 10 / float(n) / k;
      const auto put = [&](float ang, float r, float y, float u, float v, bool flat, float ny) {
        Vertex p;
        p.pos[0] = (x + r * std::sin(ang)) * 10, p.pos[1] = -y * 10, p.pos[2] = (z + r * std::cos(ang)) * 10;
        p.normal[0] = flat ? 0 : std::sin(ang), p.normal[1] = ny, p.normal[2] = flat ? 0 : std::cos(ang);
        p.color = c;
        t.verts.push_back(p), t.uvs.push_back({u, v});
      };
      put(a, r1, up + h, float(i) * arc, 0, false, 0), put(b, r1, up + h, float(i + 1) * arc, 0, false, 0);
      put(b, r0, up, float(i + 1) * arc, h * 10 / k, false, 0), put(a, r0, up, float(i) * arc, h * 10 / k, false, 0);
      put(m2, 0, up + h, 0, 0, true, -1), put(a, r1, up + h, r1 * std::sin(a) * 10 / k, r1 * std::cos(a) * 10 / k, true, -1);
      put(b, r1, up + h, r1 * std::sin(b) * 10 / k, r1 * std::cos(b) * 10 / k, true, -1);
      const auto tri = [&](int p, int q, int r) {  // (turned so its cross product points inside)
        const Vertex &A = t.verts[size_t(at + p)], &B = t.verts[size_t(at + q)], &C = t.verts[size_t(at + r)];
        float u[3], v[3], w = 0;
        for (int e = 0; e < 3; ++e) u[e] = B.pos[e] - A.pos[e], v[e] = C.pos[e] - A.pos[e];
        const float cr[3] = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
        for (int e = 0; e < 3; ++e) w += cr[e] * A.normal[e];
        if (w > 0) std::swap(q, r);
        t.tris.push_back({uint16_t(at + p), uint16_t(at + q), uint16_t(at + r)});
      };
      tri(0, 1, 2), tri(0, 2, 3), tri(4, 5, 6);
    }
  }
};

bool Built(const std::string& n, RoomModel& m) {
  Maker k{m, {}, {}};
  const uint32_t wood = 0xFFFFFFFFu, dark = 0xFF9A8A78u, red = 0xFFE05048u, blue = 0xFF5A86D8u, grey = 0xFFB8BCC4u, card = 0xFFFFE2B4u;
  if (n == "crate") {
    k.Box("planks", 0, 0, 0, 1.1f, 1.1f, 1.1f, wood);
    for (float s : {-0.5f, 0.5f})
      for (float t : {-0.5f, 0.5f}) k.Box("planks", s * 1.04f, 0, t * 1.04f, 0.12f, 1.14f, 0.12f, dark);
    for (float t : {-0.5f, 0.5f})
      for (float y : {0.0f, 1.02f}) k.Box("planks", 0, y, t * 1.04f, 1.0f, 0.12f, 0.12f, dark), k.Box("planks", t * 1.04f, y, 0, 0.12f, 0.12f, 1.0f, dark);
  } else if (n == "boxes") {
    k.Box("concrete", 0, 0, 0, 0.8f, 0.6f, 0.6f, card), k.Box("concrete", 0.05f, 0.6f, 0.02f, 0.6f, 0.45f, 0.5f, 0xFFF2D29Cu);
    k.Box("concrete", 0.75f, 0, 0.1f, 0.55f, 0.5f, 0.55f, 0xFFF7DAA8u);
  } else if (n == "barrel") {
    k.Round("metal", 0, 0, 0, 0.3f, 0.3f, 0.9f, blue);
    for (float y : {0.0f, 0.3f, 0.58f, 0.87f}) k.Round("metal", 0, y, 0, 0.32f, 0.32f, 0.03f, 0xFF44619Cu);
  } else if (n == "pallet") {
    for (int i = 0; i < 6; ++i) k.Box("planks", 0, 0.12f, -0.5f + 0.2f * float(i), 1.2f, 0.03f, 0.14f, wood);
    for (float x : {-0.52f, 0.0f, 0.52f}) k.Box("planks", x, 0, 0, 0.12f, 0.12f, 1.12f, dark);
  } else if (n == "table") {
    k.Box("planks", 0, 0.72f, 0, 1.8f, 0.05f, 0.75f, wood);
    for (float x : {-0.82f, 0.82f})
      for (float z : {-0.3f, 0.3f}) k.Box("metal", x, 0, z, 0.05f, 0.72f, 0.05f, 0xFF606468u);
  } else if (n == "bench") {
    k.Box("planks", 0, 0.42f, 0, 1.6f, 0.06f, 0.35f, wood);
    for (float x : {-0.65f, 0.65f}) k.Box("metal", x, 0, 0, 0.06f, 0.42f, 0.3f, 0xFF606468u);
  } else if (n == "shelf") {
    for (float x : {-0.9f, 0.9f})
      for (float z : {-0.2f, 0.2f}) k.Box("metal", x, 0, z, 0.05f, 2.1f, 0.05f, grey);
    for (float y : {0.1f, 0.75f, 1.4f, 2.05f}) k.Box("metal", 0, y, 0, 1.86f, 0.04f, 0.46f, grey);
    k.Box("concrete", -0.4f, 0.14f, 0, 0.6f, 0.42f, 0.4f, card), k.Box("concrete", 0.45f, 0.79f, 0, 0.5f, 0.35f, 0.38f, card);
    k.Box("concrete", -0.2f, 1.44f, 0, 0.7f, 0.4f, 0.4f, 0xFFF2D29Cu);
  } else if (n == "pillar") {
    k.Box("concrete", 0, 0, 0, 0.6f, 4, 0.6f);
  } else if (n == "round pillar") {
    k.Round("concrete", 0, 0, 0, 0.35f, 0.35f, 4, 0xFFFFFFFFu, 20);
  } else if (n == "wall") {
    k.Box("bricks", 0, 0, 0, 3, 3, 0.3f);
  } else if (n == "low wall") {
    k.Box("concrete", 0, 0, 0, 2.4f, 0.9f, 0.45f);
  } else if (n == "fence") {
    k.Panel("grid", {-15, -24, 0}, {30, 0, 0}, {0, 24, 0}, {0, 0, -1}, 0xFFFFFFFFu);
    for (float x : {-1.5f, 1.5f}) k.Round("metal", x, 0, 0, 0.04f, 0.04f, 2.5f, grey, 8);
    k.Box("metal", 0, 2.4f, 0, 3, 0.05f, 0.05f, grey);
  } else if (n == "barrier") {
    for (int i = 0; i < 13; ++i) k.Round("metal", -1.08f + 0.18f * float(i), 0.15f, 0, 0.015f, 0.015f, 0.85f, grey, 6);
    for (float y : {0.12f, 1.0f}) k.Box("metal", 0, y, 0, 2.3f, 0.05f, 0.05f, grey);
    for (float x : {-0.9f, 0.9f}) k.Box("metal", x, 0, 0, 0.06f, 0.05f, 0.6f, grey);
    for (float x : {-1.13f, 1.13f}) k.Round("metal", x, 0.1f, 0, 0.025f, 0.025f, 0.92f, grey, 8);
  } else if (n == "cone") {
    k.Box("plain", 0, 0, 0, 0.42f, 0.04f, 0.42f, 0xFFC04A18u), k.Round("plain", 0, 0.04f, 0, 0.16f, 0.10f, 0.28f, 0xFFF26A22u);
    k.Round("plain", 0, 0.32f, 0, 0.10f, 0.07f, 0.14f, 0xFFF2F2F2u), k.Round("plain", 0, 0.46f, 0, 0.07f, 0.025f, 0.24f, 0xFFF26A22u);
  } else if (n == "locker") {
    for (int i = 0; i < 4; ++i) {
      const float x = -0.6f + 0.4f * float(i);
      k.Box("metal", x, 0, 0, 0.39f, 1.9f, 0.5f, red);
      k.Box("plain", x + 0.13f, 0.95f, -0.26f, 0.03f, 0.14f, 0.03f, 0xFFDADADAu);
      for (float y : {1.55f, 1.63f, 1.71f}) k.Box("plain", x, y, -0.252f, 0.22f, 0.025f, 0.01f, 0xFF401414u);
    }
  } else if (n == "poster") {
    k.Panel("poster", {-5, -15, 0}, {10, 0, 0}, {0, 15, 0}, {0, 0, -1}, 0xFFFFFFFFu);
  } else if (n == "carpet") {
    k.Panel("red carpet", {-15, -0.15f, -10}, {30, 0, 0}, {0, 0, 20}, {0, -1, 0}, 0xFFFFFFFFu);
  } else if (n == "stage light") {
    k.Round("metal", 0, 0, 0, 0.25f, 0.06f, 0.08f, 0xFF50545Au), k.Round("metal", 0, 0.08f, 0, 0.03f, 0.03f, 1.7f, 0xFF50545Au, 8);
    k.Box("plain", 0, 1.72f, 0, 0.4f, 0.32f, 0.3f, 0xFF2A2C30u), k.Box("plain", 0, 1.76f, -0.16f, 0.32f, 0.24f, 0.02f, 0xFFFFF6D8u);
  } else if (n == "man") {  // (the preview's: how big a man is)
    const uint32_t skin = 0xFFD8A884u, tights = 0xFF2F7A48u, boot = 0xFF2A2C30u;
    for (float x : {-0.12f, 0.12f}) k.Round("plain", x, 0, 0, 0.09f, 0.08f, 0.35f, boot, 10), k.Round("plain", x, 0.35f, 0, 0.08f, 0.12f, 0.6f, tights, 10);
    k.Round("plain", 0, 0.92f, 0, 0.19f, 0.27f, 0.6f, skin, 12);
    for (float x : {-0.34f, 0.34f}) k.Round("plain", x, 0.8f, 0, 0.055f, 0.085f, 0.72f, skin, 8);
    k.Round("plain", 0, 1.52f, 0, 0.07f, 0.07f, 0.1f, skin, 8), k.Round("plain", 0, 1.6f, 0, 0.1f, 0.11f, 0.26f, skin, 12);
  } else if (n == "block") {  // (never drawn in the game: something to bump into)
    k.Box("plain", 0, 0, 0, 1, 2, 1, 0xFF60C0FFu);
  } else {
    return false;
  }
  return true;
}

}  // namespace

bool LoadRoomModel(const std::string& what, const std::string& game_pac, int tip, const std::string& picture, RoomModel& out, std::string* error) {
  static std::mutex one_at_a_time;  // (the 3D view loads beside a build; the game's files are kept between calls)
  const std::lock_guard<std::mutex> hold(one_at_a_time);
  out = RoomModel();
  error->clear();
  const auto starts = [&](const char* p) { return what.rfind(p, 0) == 0; };
  if (starts("builtin:")) {
    if (!Built(what.substr(8), out)) return *error = "there is no object \"" + what.substr(8) + "\"", false;
  } else if (starts("game:")) {
    const size_t c = what.find(':', 5);
    if (c == std::string::npos || !FromGame(game_pac, what.substr(5, c - 5), what.substr(c + 1), out, error)) return error->empty() ? (*error = "unknown object " + what, false) : false;
  } else if (starts("weapon:")) {
    static std::string of;
    static std::vector<StockWeapon> all;
    if (of != game_pac) {
      if (!StockWeapons(game_pac + "/bg/bgEtc.pac", all, error)) return false;
      of = game_pac;
    }
    const auto it = std::find_if(all.begin(), all.end(), [&](const StockWeapon& w) { return std::to_string(w.id) == what.substr(7); });
    if (it == all.end() || !FromWeapon(it->pack, out)) return *error = "the game's weapon " + what.substr(7) + " can't be read", false;
  } else if (starts("weaponpack:")) {
    Bytes b;
    if (!ReadFile(what.substr(11), b) || !FromWeapon(b, out)) return *error = "the weapon can't be read", false;
  } else if (!FromFile(what, tip, out, error)) {
    return false;
  }
  if (!starts("builtin:") && tip && (starts("game:") || starts("weapon")))
    for (auto& p : out.parts)
      for (auto& v : p.verts)
        for (float* w : {v.pos, v.normal})
          for (int e = 0; e < (tip & 3); ++e) { const float y = w[1]; w[1] = w[2], w[2] = -y; }
  if (!picture.empty()) {
    Image img;
    if (!LoadImageFile(picture, img)) return *error = "the picture " + U8(fs::u8path(picture).filename()) + " can't be read", false;
    out.pictures.clear(), out.soft.clear();
    AddPicture(out, img, "p0");
    for (auto& p : out.parts) {
      p.picture = 0;
      for (auto& v : p.verts) v.color = 0xFFFFFFFFu;
    }
  }
  float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
  for (const auto& p : out.parts)
    for (const auto& v : p.verts)
      for (int k = 0; k < 3; ++k) lo[k] = std::min(lo[k], v.pos[k]), hi[k] = std::max(hi[k], v.pos[k]);
  const float off[3] = {(lo[0] + hi[0]) / 2, hi[1], (lo[2] + hi[2]) / 2};
  for (auto& p : out.parts)
    for (auto& v : p.verts)
      for (int k = 0; k < 3; ++k) v.pos[k] -= off[k];
  for (int k = 0; k < 3; ++k) out.lo[k] = lo[k] - off[k], out.hi[k] = hi[k] - off[k], out.off[k] = off[k];
  return true;
}

std::string RoomModelObj(const RoomModel& m, const std::string& name, bool at_origin, std::string& mtl) {
  std::string t = "mtllib " + name + ".mtl\n";
  char b[160];
  mtl.clear();
  size_t base = 1;
  for (size_t k = 0; k < m.parts.size(); ++k) {
    const auto& p = m.parts[k];
    const std::string look = "look" + std::to_string(k);
    mtl += "newmtl " + look + "\nKd 1 1 1\n";
    if (p.picture >= 0) mtl += "map_Kd " + name + "_" + std::to_string(p.picture) + ".png\n";
    t += "o part" + std::to_string(k) + "\nusemtl " + look + "\n";
    for (const auto& v : p.verts) {
      const float x = v.pos[0] + (at_origin ? m.off[0] : 0), y = v.pos[1] + (at_origin ? m.off[1] : 0), z = v.pos[2] + (at_origin ? m.off[2] : 0);
      std::snprintf(b, sizeof b, "v %.5g %.5g %.5g %.4g %.4g %.4g\n", x / 10, -y / 10, -z / 10, ((v.color >> 16) & 255) / 255.0, ((v.color >> 8) & 255) / 255.0, (v.color & 255) / 255.0);
      t += b;
    }
    for (const auto& u : p.uvs) std::snprintf(b, sizeof b, "vt %.6g %.6g\n", u[0], 1 - u[1]), t += b;
    for (const auto& v : p.verts) std::snprintf(b, sizeof b, "vn %.4g %.4g %.4g\n", v.normal[0], -v.normal[1], -v.normal[2]), t += b;
    for (const auto& q : p.tris) {
      const size_t a = base + q[0], c = base + q[2], d = base + q[1];  // (round the file's way)
      std::snprintf(b, sizeof b, "f %zu/%zu/%zu %zu/%zu/%zu %zu/%zu/%zu\n", a, a, a, c, c, c, d, d, d);
      t += b;
    }
    base += p.verts.size();
  }
  return t;
}

float SensibleScale(const RoomModel& m) {
  const float most = std::max({m.hi[0] - m.lo[0], m.hi[1] - m.lo[1], m.hi[2] - m.lo[2]}) / 10;  // metres
  if (most <= 0) return 1;
  for (float s : {1.0f, 0.01f, 0.001f, 100.0f, 1000.0f, 0.0254f})
    if (most * s >= 0.08f && most * s <= 14) return s;
  return 1.5f / most;
}

std::vector<std::array<float, 2>> Outline(const RoomModel& m, const float scale[3], float y_off) {
  // (heights above the floor in units; a man is about 18 high)
  std::vector<std::array<float, 2>> pts;
  constexpr float kShin = 2.5f, kHead = 19.0f;
  float top = 0;
  for (const auto& p : m.parts)
    for (const auto& t : p.tris) {
      std::array<std::array<float, 3>, 3> c;
      for (size_t k = 0; k < 3; ++k) {
        const auto& v = p.verts[t[k]];
        c[k] = {v.pos[0] * scale[0], -v.pos[1] * scale[1] + y_off, v.pos[2] * scale[2]};
        top = std::max(top, c[k][1]);
      }
      // the triangle cut to the band: its corners in it, and where its edges cross the band's two heights
      for (size_t k = 0; k < 3; ++k) {
        const auto &a = c[k], &b = c[(k + 1) % 3];
        if (a[1] >= kShin && a[1] <= kHead) pts.push_back({a[0], a[2]});
        for (float h : {kShin, kHead})
          if ((a[1] - h) * (b[1] - h) < 0) {
            const float f = (h - a[1]) / (b[1] - a[1]);
            pts.push_back({a[0] + f * (b[0] - a[0]), a[2] + f * (b[2] - a[2])});
          }
      }
    }
  if (pts.size() < 3 || top < 3) return {};
  std::sort(pts.begin(), pts.end());
  pts.erase(std::unique(pts.begin(), pts.end()), pts.end());
  std::vector<std::array<float, 2>> h(2 * pts.size() + 2);
  size_t k = 0;
  const auto cross = [](const std::array<float, 2>& o, const std::array<float, 2>& a, const std::array<float, 2>& b) {
    return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]);
  };
  for (size_t i = 0; i < pts.size(); ++i) {
    while (k >= 2 && cross(h[k - 2], h[k - 1], pts[i]) <= 0) --k;
    h[k++] = pts[i];
  }
  for (size_t i = pts.size() - 1, t = k + 1; i-- > 0;) {
    while (k >= t && cross(h[k - 2], h[k - 1], pts[i]) <= 0) --k;
    h[k++] = pts[i];
  }
  h.resize(k > 1 ? k - 1 : k);
  // (a thing as thin as a sheet gets some thickness)
  float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
  for (const auto& p : pts) x0 = std::min(x0, p[0]), x1 = std::max(x1, p[0]), z0 = std::min(z0, p[1]), z1 = std::max(z1, p[1]);
  if (h.size() < 3 || x1 - x0 < 0.6f || z1 - z0 < 0.6f) {
    if (x1 - x0 < 0.6f) { const float c = (x0 + x1) / 2; x0 = c - 0.4f, x1 = c + 0.4f; }
    if (z1 - z0 < 0.6f) { const float c = (z0 + z1) / 2; z0 = c - 0.4f, z1 = c + 0.4f; }
    return {{x0, z0}, {x1, z0}, {x1, z1}, {x0, z1}};
  }
  while (h.size() > 12) {  // (the corner that matters least goes)
    size_t least = 0;
    float area = 1e18f;
    for (size_t i = 0; i < h.size(); ++i)
      if (const float a = std::fabs(cross(h[(i + h.size() - 1) % h.size()], h[i], h[(i + 1) % h.size()])); a < area) area = a, least = i;
    h.erase(h.begin() + long(least));
  }
  return h;
}

const std::vector<RoomThing>& RoomThings() {
  static const std::vector<RoomThing> all = {
      {"game:78PL:1090", "Sofa", "Furniture", true},
      {"game:78PL:1091", "Fridge", "Furniture", true},
      {"game:78GL:1026", "Vending machine", "Furniture", true},
      {"game:78GM:1002", "TV", "Furniture", true},
      {"game:78GM:1007", "Office desk", "Furniture"},
      {"game:78GM:1019", "Office chair", "Furniture"},
      {"game:78GM:1021", "Bust", "Furniture"},
      {"game:78GM:1000", "Weight rack", "Furniture"},
      {"game:78GM:1009", "Laptop", "Furniture", false, 0, 180},
      {"builtin:locker", "Red lockers", "Furniture", true},
      {"builtin:bench", "Wooden bench", "Furniture"},
      {"builtin:table", "Work table", "Furniture"},
      {"builtin:shelf", "Metal shelf with boxes", "Furniture", true},
      {"game:78HW:1134", "White flight case", "Backstage"},
      {"game:78HW:1135", "Black flight case", "Backstage"},
      {"game:78HW:1133", "Stage cart", "Backstage"},
      {"game:78GL:1025", "Laundry cart", "Backstage"},
      {"game:78IS:1118", "TV camera", "Backstage"},
      {"game:78IS:1112", "Steel door", "Backstage", true},
      {"game:78HW:1132", "Roller shutter", "Backstage", true},
      {"builtin:crate", "Wooden crate", "Backstage"},
      {"builtin:boxes", "Cardboard boxes", "Backstage"},
      {"builtin:barrel", "Steel drum", "Backstage"},
      {"builtin:pallet", "Pallet", "Backstage"},
      {"builtin:stage light", "Stage light", "Backstage"},
      {"builtin:cone", "Traffic cone", "Backstage"},
      {"builtin:barrier", "Crowd barrier", "Backstage"},
      {"game:78PK:1040+1041", "Black car", "Vehicles"},
      {"game:78PK:1043+1044", "Red car", "Vehicles"},
      {"game:78AP:1226", "Limousine", "Vehicles"},
      {"game:78PK:1061", "Truck trailer", "Vehicles"},
      {"builtin:wall", "Brick wall", "Building"},
      {"builtin:low wall", "Low concrete wall", "Building"},
      {"builtin:pillar", "Square pillar", "Building"},
      {"builtin:round pillar", "Round pillar", "Building"},
      {"builtin:fence", "Wire fence", "Building"},
      {"builtin:poster", "Poster (your picture)", "Building", true, 1.2f},
      {"builtin:carpet", "Carpet", "Building"},
      {"builtin:block", "Invisible wall", "Building"},
  };
  return all;
}

const RoomThing* RoomThingOf(const std::string& what) {
  for (const auto& t : RoomThings())
    if (t.what == what) return &t;
  return nullptr;
}
std::string RoomThingName(const std::string& what) {
  if (const RoomThing* t = RoomThingOf(what)) return t->name;
  return U8(fs::u8path(what).filename());
}

}  // namespace svrfmt
