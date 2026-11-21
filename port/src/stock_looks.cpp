// WWE SmackDown vs. Raw 2011 - stock looks (stock_looks.h; suggestion 0df1ea).
//
// A stock superstar's attire is one model pac entry (pac\ch\chNNN.pac EMD <id><attire>2): a PACH of JBOY models -
// 0x0 the body, 0x2710 hair / beard cards (bald superstars have none), 0x4e20 the lashes, 0x7530.. blood - and
// texture bundles; each model has its own node table (names; mesh palettes are node index + 1) and finds its
// textures by name in the pac's bundles. A Create-a-Superstar part (pac\edit\edNN.pac Mnnn, the record's model) has
// an in-game model (its first JBOY, child 0x7d0..0x833) on the same bone names, and samples the CAW atlas the editor
// bakes ("all0" / "all1"): for a hair that is the part's own texture Tnnn (UVs 0-1), one grey colour map per
// material (9 / 10 / 11, in entry order) tinted by the record's colour bands, and a normal map each.
// So a look: the parts' meshes go into the attire's 0x2710 model (their bones joined by name), their textures are
// tinted, DXT-packed and added to the bundle that has "normal", and parts on the head bone (atama) are moved from
// the CAW template head (ed04 M000's) onto this superstar's - top-centre onto top-centre, scaled by width and
// depth, then the look's nudge. The part's specular (0.5, its colour map as the specular map) lit the crown white
// under the arena lights: 0, as the stock hair cards. Tested on Stone Cold (101) with hair ed10 record 9.
#include "stock_looks.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>

#include <rex/logging.h>

#include "../modmaker/svrfmt/jboy.h"
#include "../modmaker/svrfmt/pac.h"
#include "../modmaker/svrfmt/texture.h"

namespace fs = std::filesystem;

namespace svr2011::stock_looks {
namespace {

using svrfmt::Bytes;

constexpr uint32_t kHairModel = 0x2710, kPartFirst = 0x7d0, kPartEnd = 0x834;
constexpr int kMaxTexture = 512;

uint16_t Le16(const uint8_t* p) { return uint16_t(p[0] | p[1] << 8); }

std::string Trim(std::string s) {
  while (!s.empty() && std::isspace(uint8_t(s.back()))) s.pop_back();
  size_t i = 0;
  while (i < s.size() && std::isspace(uint8_t(s[i]))) ++i;
  return s.substr(i);
}

// The pacs of pac\edit, read once per start.
std::mutex g_mu;
std::map<std::string, std::shared_ptr<svrfmt::Epac>> g_pacs;

std::shared_ptr<svrfmt::Epac> EditPac(const fs::path& pac_dir, const std::string& name) {
  std::lock_guard lock(g_mu);
  auto& p = g_pacs[name];
  if (!p) {
    Bytes d;
    auto e = std::make_shared<svrfmt::Epac>();
    if (svrfmt::ReadFile((pac_dir / "edit" / name).string(), d) && svrfmt::EpacRead(d, *e)) p = e;
  }
  return p;
}

const svrfmt::EpacEntry* Entry(const svrfmt::Epac& e, const std::string& name) {
  for (const auto& g : e.groups)
    for (const auto& en : g.entries)
      if (en.name == name) return &en;
  return nullptr;
}

// A PACH (packed or not) -> its children, unpacked, in id order.
std::vector<svrfmt::PachEntry> Kids(const Bytes& entry) {
  std::vector<svrfmt::PachEntry> k;
  if (!svrfmt::PachRead(svrfmt::Unpack(entry), k)) k.clear();
  for (auto& c : k) c.data = svrfmt::Unpack(c.data);
  std::sort(k.begin(), k.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
  return k;
}

// edit.pac EDIT/MENU child 0 -> category's records (60 bytes, little-endian, after a 12-byte header).
bool MenuRecord(const fs::path& pac_dir, uint32_t cat, uint32_t rec, Bytes& out) {
  const auto e = EditPac(pac_dir, "edit.pac");
  const auto* menu = e ? Entry(*e, "MENU") : nullptr;
  if (!menu) return false;
  const auto top = Kids(menu->data);
  const auto c0 = std::find_if(top.begin(), top.end(), [](const auto& c) { return c.id == 0; });
  if (c0 == top.end()) return false;
  const auto cats = Kids(c0->data);
  const auto c = std::find_if(cats.begin(), cats.end(), [&](const auto& k) { return k.id == cat; });
  if (c == cats.end() || c->data.size() < 12 || rec >= Le16(c->data.data()) || 12 + 60 * (rec + 1) > c->data.size())
    return false;
  out.assign(c->data.begin() + 12 + 60 * rec, c->data.begin() + 12 + 60 * (rec + 1));
  return true;
}

std::string EdPac(uint32_t cat) {
  char n[16];
  std::snprintf(n, sizeof n, "ed%02u.pac", cat);
  return n;
}

// A part's in-game model: Mnnn's first JBOY child in 0x7d0..0x833.
bool PartModel(const fs::path& pac_dir, uint32_t cat, uint32_t model, svrfmt::Model& out) {
  const auto e = EditPac(pac_dir, EdPac(cat));
  char n[8];
  std::snprintf(n, sizeof n, "M%03X", model);
  const auto* en = e ? Entry(*e, n) : nullptr;
  if (!en) return false;
  for (const auto& k : Kids(en->data))
    if (k.id >= kPartFirst && k.id < kPartEnd && svrfmt::IsJboy(k.data)) return svrfmt::JboyRead(k.data, out);
  return false;
}

struct Tga {
  uint32_t id = 0;
  int w = 0, h = 0;
  uint8_t pal[256][4] = {};  // B G R A
  Bytes idx;                 // top-down
  bool grey = true;
};

bool ReadTga(const Bytes& raw, Tga& t) {
  if (raw.size() < 18 + 1024 || raw[1] != 1 || raw[2] != 1 || raw[16] != 8 || raw[7] != 32) return false;
  const size_t o = 18 + raw[0];
  const uint32_t first = Le16(&raw[3]), n = Le16(&raw[5]);
  t.w = Le16(&raw[12]), t.h = Le16(&raw[14]);
  if (first || n > 256 || t.w <= 0 || t.h <= 0 || o + 4 * n + size_t(t.w) * t.h > raw.size()) return false;
  for (uint32_t i = 0; i < n; ++i) {
    std::memcpy(t.pal[i], &raw[o + 4 * i], 4);
    if (t.pal[i][0] != t.pal[i][1] || t.pal[i][1] != t.pal[i][2]) t.grey = false;
  }
  const uint8_t* src = &raw[o + 4 * n];
  t.idx.resize(size_t(t.w) * t.h);
  const bool top_down = raw[17] & 0x20;
  for (int y = 0; y < t.h; ++y)
    std::memcpy(&t.idx[size_t(y) * t.w], src + size_t(top_down ? y : t.h - 1 - y) * t.w, size_t(t.w));
  return true;
}

// The part's texture Tnnn: its colour maps (grey palettes) and normals, each in entry order.
bool PartTextures(const fs::path& pac_dir, uint32_t cat, uint32_t tex, std::vector<Tga>& cols, std::vector<Tga>& nrms) {
  const auto e = EditPac(pac_dir, EdPac(cat));
  char n[8];
  std::snprintf(n, sizeof n, "T%03X", tex);
  const auto* en = e ? Entry(*e, n) : nullptr;
  if (!en) return false;
  for (const auto& k : Kids(en->data)) {
    Tga t;
    t.id = k.id;
    if (ReadTga(k.data, t)) (t.grey ? cols : nrms).push_back(std::move(t));
  }
  return !cols.empty();
}

// The share of a mesh's UVs on texels of t that aren't clear (0-1). (Clothes: a CAW clothing texture is one colour
// map per body area - torso 512 x 512, arms 256 x 512... - and the mesh's material number doesn't say which; its
// UVs fit one map's drawn area, the others' mostly clear)
float OnDrawn(const Tga& t, const std::vector<std::array<float, 2>>& uvs) {
  if (uvs.empty() || t.w <= 0 || t.h <= 0) return 0;
  size_t on = 0;
  for (const auto& uv : uvs) {
    const float u = uv[0] - std::floor(uv[0]), v = uv[1] - std::floor(uv[1]);
    const int x = std::min(int(u * float(t.w)), t.w - 1), y = std::min(int(v * float(t.h)), t.h - 1);
    on += t.pal[t.idx[size_t(y) * t.w + size_t(x)]][3] > 0;
  }
  return float(on) / float(uvs.size());
}

// A TGA as a DDS: the palette tinted band by band (bands: the record's band ends, colours one per band), at most
// 512 px, DXT5 (alpha: hair cards cut out) or DXT1 (normals, drawn opaque).
Bytes TgaDds(const Tga& t, const uint8_t bands[4], const std::vector<std::array<uint8_t, 3>>& colours, bool normal) {
  uint8_t lut[256][4];
  for (int i = 0; i < 256; ++i) {
    uint8_t b = t.pal[i][0], g = t.pal[i][1], r = t.pal[i][2], a = normal ? 255 : t.pal[i][3];
    if (!normal && !colours.empty()) {
      int k = 0;
      while (k < 3 && bands[k] && i > bands[k]) ++k;
      const auto& c = colours[std::min<size_t>(size_t(k), colours.size() - 1)];
      r = uint8_t(r * c[0] / 255), g = uint8_t(g * c[1] / 255), b = uint8_t(b * c[2] / 255);
    }
    lut[i][0] = r, lut[i][1] = g, lut[i][2] = b, lut[i][3] = a;
  }
  svrfmt::Image img;
  img.w = t.w, img.h = t.h;
  img.rgba.resize(size_t(t.w) * t.h * 4);
  for (size_t p = 0; p < t.idx.size(); ++p) std::memcpy(&img.rgba[p * 4], lut[t.idx[p]], 4);
  while (img.w > kMaxTexture || img.h > kMaxTexture) img = svrfmt::Resize(img, std::max(1, img.w / 2), std::max(1, img.h / 2));
  return svrfmt::DdsEncode(img, normal ? svrfmt::DxtFormat::kDxt1 : svrfmt::DxtFormat::kDxt5);
}

// Vertices whose strongest influence is on node `bone` (at least 0.5).
void BonePoints(const svrfmt::Model& m, const char* bone, std::vector<std::array<float, 3>>& out) {
  for (const auto& s : m.meshes) {
    const size_t n = s.weights.size();
    for (size_t k = 0; k < s.verts.size(); ++k) {
      int best = -1;
      float bw = 0;
      for (size_t j = 0; j < n; ++j) {
        if (k >= s.weights[j].size()) continue;
        const auto& w = s.weights[j][k];
        const uint8_t slot = w.bones[0];
        if (slot == 255 || slot >= s.palette.size() || s.palette[slot] <= 0 || w.weight <= bw) continue;
        best = s.palette[slot] - 1, bw = w.weight;
      }
      if (best >= 0 && size_t(best) < m.nodes.size() && m.nodes[size_t(best)].name == bone && bw >= 0.5f)
        out.push_back({s.verts[k].pos[0], s.verts[k].pos[1], s.verts[k].pos[2]});
    }
  }
}

struct Box {
  float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
  bool ok = false;
};
Box BoxOf(const std::vector<std::array<float, 3>>& pts) {
  Box b;
  for (const auto& p : pts)
    for (int c = 0; c < 3; ++c) b.lo[c] = std::min(b.lo[c], p[c]), b.hi[c] = std::max(b.hi[c], p[c]);
  b.ok = pts.size() >= 16;
  return b;
}

// The joined model's node for part node i (by name; made with its parents when missing).
int JoinNode(svrfmt::Model& to, const svrfmt::Model& from, int i, int depth = 0) {
  if (i < 0 || size_t(i) >= from.nodes.size() || depth > 64) return -1;
  const auto& n = from.nodes[size_t(i)];
  for (size_t k = 0; k < to.nodes.size(); ++k)
    if (to.nodes[k].name == n.name) return int(k);
  svrfmt::Node c = n;
  c.parent = JoinNode(to, from, n.parent, depth + 1);
  to.nodes.push_back(c);
  return int(to.nodes.size() - 1);
}

// -- The body fit (clothes) -----------------------------------------------------------------------------------------
// A CAW part and a stock body share the T-pose and the bone lengths; the stock forearm is bent 20 degrees at the
// elbow (l_kote r.z 0.35) and the head bone sits lower. Clothing parts mostly carry no node table: their palettes
// index the CAW's standard skeleton (ed24 M000 has it, 115 nodes; the stock one lacks only the cloth-sway hira_a06..
// a15). A) each vertex goes from the CAW bind pose to this body's, blended by its own weights (per bone: stock world
// x CAW world^-1, a missing bone by its nearest ancestor's); the part's nodes then take the body's t / r, so the
// joined model binds them as the body does. B) stock bodies are bulkier: a vertex inside the body or nearer than
// kMargin to it (the nearest body vertex on the same bone or a neighbour, along that vertex's normal) is pushed out,
// and the pushes are smoothed over the part's mesh so its panels move together - never below the push a vertex needs.
struct M34 {
  float m[3][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};
};
M34 Mul(const M34& a, const M34& b) {
  M34 c;
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 4; ++j)
      c.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j] + (j == 3 ? a.m[i][3] : 0);
  return c;
}
M34 Rigid(const float t[3], const float r[3]) {  // T(t) Rz Ry Rx
  const float cx = std::cos(r[0]), sx = std::sin(r[0]), cy = std::cos(r[1]), sy = std::sin(r[1]), cz = std::cos(r[2]),
              sz = std::sin(r[2]);
  M34 o;
  o.m[0][0] = cz * cy, o.m[0][1] = cz * sy * sx - sz * cx, o.m[0][2] = cz * sy * cx + sz * sx;
  o.m[1][0] = sz * cy, o.m[1][1] = sz * sy * sx + cz * cx, o.m[1][2] = sz * sy * cx - cz * sx;
  o.m[2][0] = -sy, o.m[2][1] = cy * sx, o.m[2][2] = cy * cx;
  for (int i = 0; i < 3; ++i) o.m[i][3] = t[i];
  return o;
}
M34 InvRigid(const M34& a) {
  M34 o;
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j) o.m[i][j] = a.m[j][i];
  for (int i = 0; i < 3; ++i) o.m[i][3] = -(o.m[i][0] * a.m[0][3] + o.m[i][1] * a.m[1][3] + o.m[i][2] * a.m[2][3]);
  return o;
}
std::vector<M34> Worlds(const std::vector<svrfmt::Node>& nodes) {
  std::vector<M34> w(nodes.size());
  std::vector<int8_t> done(nodes.size(), 0);
  for (size_t i = 0; i < nodes.size(); ++i) {
    std::vector<size_t> chain;  // (i up to the first done or root)
    for (size_t k = i; k < nodes.size() && !done[k] && chain.size() <= nodes.size(); k = size_t(nodes[k].parent)) {
      chain.push_back(k);
      if (nodes[k].parent < 0) break;
    }
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
      const auto& n = nodes[*it];
      const M34 l = Rigid(n.t, n.r);
      w[*it] = n.parent >= 0 && size_t(n.parent) < nodes.size() ? Mul(w[size_t(n.parent)], l) : l;
      done[*it] = 1;
    }
  }
  return w;
}
// The node a vertex leans on most (-1: none), as a node index of m.
int TopNode(const svrfmt::Model& m, const svrfmt::Mesh& s, size_t k) {
  int best = -1;
  float bw = 0;
  for (const auto& blk : s.weights) {
    if (k >= blk.size()) continue;
    const auto& w = blk[k];
    const uint8_t slot = w.bones[0];
    if (slot == 255 || slot >= s.palette.size() || s.palette[slot] <= 0 || w.weight <= bw) continue;
    if (size_t(s.palette[slot] - 1) < m.nodes.size()) best = s.palette[slot] - 1, bw = w.weight;
  }
  return best;
}

struct BodyFitStats {
  size_t verts = 0, pushed = 0, skinned = 0;
  float most = 0;
};

void BodyFit(svrfmt::Model& part, const svrfmt::Model& body, const svrfmt::Model& skel, BodyFitStats& st) {
  constexpr float kMargin = 0.10f, kCell = 0.25f;
  constexpr int kReach = 2;  // (cells each way: the nearest body vertex within ~0.5)
  if (part.nodes.empty()) part.nodes = skel.nodes;
  std::map<std::string, int> body_ix;
  for (size_t i = 0; i < body.nodes.size(); ++i) body_ix.emplace(body.nodes[i].name, int(i));
  const auto wc = Worlds(part.nodes), wb = Worlds(body.nodes);
  // per part node: its body node (itself or its nearest ancestor there) and the move
  std::vector<int> on_body(part.nodes.size(), -1);
  std::vector<M34> d(part.nodes.size());
  for (size_t i = 0; i < part.nodes.size(); ++i) {
    size_t k = i;
    for (int depth = 0; depth < 64 && k < part.nodes.size(); ++depth) {
      if (const auto f = body_ix.find(part.nodes[k].name); f != body_ix.end()) {
        on_body[i] = f->second;
        d[i] = Mul(wb[size_t(f->second)], InvRigid(wc[k]));
        break;
      }
      if (part.nodes[k].parent < 0) break;
      k = size_t(part.nodes[k].parent);
    }
  }
  // the body's vertices in a grid: position, normal, top node
  struct BV {
    float p[3], n[3];
    int node;
    uint32_t ms, vi;  // (its mesh and vertex: C takes its weights)
  };
  std::vector<BV> bv;
  size_t pal_cap = 0;  // (a part mesh's palette grows to at most the body's biggest: the game draws those)
  for (size_t mi = 0; mi < body.meshes.size(); ++mi) {
    const auto& s = body.meshes[mi];
    pal_cap = std::max(pal_cap, s.palette.size());
    for (size_t k = 0; k < s.verts.size(); ++k) {
      const auto& v = s.verts[k];
      bv.push_back({{v.pos[0], v.pos[1], v.pos[2]}, {v.normal[0], v.normal[1], v.normal[2]}, TopNode(body, s, k),
                    uint32_t(mi), uint32_t(k)});
    }
  }
  pal_cap = std::min<size_t>(pal_cap, 255);
  // (the models' normals point into the body - stock and CAW alike, 95-100% of a torso mesh's: measured against
  // each mesh's centre, and turned outward when most point in, so the push goes out of the body, not into it)
  {
    double out = 0;
    size_t at = 0;
    for (const auto& s : body.meshes) {
      if (s.verts.empty()) continue;
      float c[3] = {};
      for (size_t k = 0; k < s.verts.size(); ++k)
        for (int i = 0; i < 3; ++i) c[i] += bv[at + k].p[i] / float(s.verts.size());
      for (size_t k = 0; k < s.verts.size(); ++k, ++at)
        for (int i = 0; i < 3; ++i) out += double(bv[at].n[i]) * (bv[at].p[i] - c[i]);
    }
    if (out < 0)
      for (auto& b : bv)
        for (float& x : b.n) x = -x;
    // (then vertex by vertex against its bone's axis - from the bone to its first child: a normal clearly pointing
    // at the axis is turned; a limb's mesh is no help to the mesh-centre test above)
    std::vector<int> child(body.nodes.size(), -1);
    for (size_t i = body.nodes.size(); i-- > 0;)
      if (const int pa = body.nodes[i].parent; pa >= 0 && size_t(pa) < child.size()) child[size_t(pa)] = int(i);
    for (auto& b : bv) {
      if (b.node < 0 || size_t(b.node) >= wb.size()) continue;
      const M34& a = wb[size_t(b.node)];
      float A[3] = {a.m[0][3], a.m[1][3], a.m[2][3]}, B[3] = {A[0], A[1], A[2]};
      if (const int ch = child[size_t(b.node)]; ch >= 0)
        for (int i = 0; i < 3; ++i) B[i] = wb[size_t(ch)].m[i][3];
      float ab[3], ap[3], l2 = 0, t = 0;
      for (int i = 0; i < 3; ++i) ab[i] = B[i] - A[i], ap[i] = b.p[i] - A[i], l2 += ab[i] * ab[i], t += ab[i] * ap[i];
      t = l2 > 1e-8f ? std::clamp(t / l2, 0.0f, 1.0f) : 0.0f;
      float ref[3], rl = 0, dn = 0;
      for (int i = 0; i < 3; ++i) ref[i] = ap[i] - t * ab[i], rl += ref[i] * ref[i], dn += ref[i] * b.n[i];
      if (dn < -0.3f * std::sqrt(rl))
        for (float& x : b.n) x = -x;
    }
  }
  std::map<std::string, int> part_ix;
  for (size_t i = 0; i < part.nodes.size(); ++i) part_ix.emplace(part.nodes[i].name, int(i));
  const auto key = [&](const float* p, int dx, int dy, int dz) {
    return std::array<int, 3>{int(std::floor(p[0] / kCell)) + dx, int(std::floor(p[1] / kCell)) + dy,
                              int(std::floor(p[2] / kCell)) + dz};
  };
  std::map<std::array<int, 3>, std::vector<uint32_t>> grid;
  for (size_t i = 0; i < bv.size(); ++i) grid[key(bv[i].p, 0, 0, 0)].push_back(uint32_t(i));
  const auto near_bones = [&](int a, int b) {  // (body node indices: the same bone, a parent or a child)
    if (a < 0 || b < 0) return true;
    return a == b || body.nodes[size_t(a)].parent == b || body.nodes[size_t(b)].parent == a;
  };
  for (auto& s : part.meshes) {
    const size_t nv = s.verts.size();
    std::vector<std::array<float, 3>> need(nv, {0, 0, 0});
    std::vector<int> top(nv, -1);
    std::vector<const BV*> skin(nv, nullptr);  // (the body vertex each one was measured against)
    // A) the bone move
    for (size_t k = 0; k < nv; ++k) {
      float pos[3] = {}, nrm[3] = {}, total = 0;
      for (const auto& blk : s.weights) {
        if (k >= blk.size()) continue;
        const auto& w = blk[k];
        const uint8_t slot = w.bones[0];
        if (slot == 255 || slot >= s.palette.size() || s.palette[slot] <= 0 || w.weight <= 0) continue;
        const size_t node = size_t(s.palette[slot] - 1);
        if (node >= part.nodes.size()) continue;
        const M34& m = d[node];
        const float* p = s.verts[k].pos;
        const float* n = s.verts[k].normal;
        for (int c = 0; c < 3; ++c) {
          pos[c] += w.weight * (m.m[c][0] * p[0] + m.m[c][1] * p[1] + m.m[c][2] * p[2] + m.m[c][3]);
          nrm[c] += w.weight * (m.m[c][0] * n[0] + m.m[c][1] * n[1] + m.m[c][2] * n[2]);
        }
        total += w.weight;
      }
      if (total > 0) {
        const float len = std::sqrt(nrm[0] * nrm[0] + nrm[1] * nrm[1] + nrm[2] * nrm[2]);
        for (int c = 0; c < 3; ++c) {
          s.verts[k].pos[c] = pos[c] / total;
          if (len > 1e-6f) s.verts[k].normal[c] = nrm[c] / len;
        }
      }
      const int t = TopNode(part, s, k);
      top[k] = t >= 0 ? on_body[size_t(t)] : -1;
    }
    // B) the push out of the body
    for (size_t k = 0; k < nv; ++k) {
      const float* p = s.verts[k].pos;
      const BV* best = nullptr;
      float bd = 1e30f;
      for (int pass = 0; pass < 2 && !best; ++pass)  // (the same bone or a neighbour; else any)
        for (int dx = -kReach; dx <= kReach; ++dx)
          for (int dy = -kReach; dy <= kReach; ++dy)
            for (int dz = -kReach; dz <= kReach; ++dz) {
              const auto g = grid.find(key(p, dx, dy, dz));
              if (g == grid.end()) continue;
              for (uint32_t i : g->second) {
                const BV& b = bv[i];
                if (pass == 0 && !near_bones(b.node, top[k])) continue;
                const float e = (b.p[0] - p[0]) * (b.p[0] - p[0]) + (b.p[1] - p[1]) * (b.p[1] - p[1]) +
                                (b.p[2] - p[2]) * (b.p[2] - p[2]);
                if (e < bd) bd = e, best = &b;
              }
            }
      if (!best) continue;
      skin[k] = best;
      const float gap = (p[0] - best->p[0]) * best->n[0] + (p[1] - best->p[1]) * best->n[1] + (p[2] - best->p[2]) * best->n[2];
      if (gap < kMargin)
        for (int c = 0; c < 3; ++c) need[k][c] = (kMargin - gap) * best->n[c];
    }
    // the pushes smoothed over the mesh (4 passes), each vertex keeping at least its own along its own direction
    std::vector<std::vector<uint32_t>> adj(nv);
    for (const auto& strip : s.strips)
      for (const auto& t : svrfmt::StripToTriangles(strip.indices))
        for (int a = 0; a < 3; ++a)
          for (int b = 0; b < 3; ++b)
            if (a != b && t[size_t(a)] < nv && t[size_t(b)] < nv) adj[t[size_t(a)]].push_back(t[size_t(b)]);
    auto push = need;
    for (int pass = 0; pass < 4; ++pass) {
      auto next = push;
      for (size_t k = 0; k < nv; ++k) {
        if (adj[k].empty()) continue;
        std::array<float, 3> sum = push[k];
        for (uint32_t j : adj[k])
          for (int c = 0; c < 3; ++c) sum[c] += push[j][c];
        for (int c = 0; c < 3; ++c) next[k][c] = sum[c] / float(adj[k].size() + 1);
        const float own2 = need[k][0] * need[k][0] + need[k][1] * need[k][1] + need[k][2] * need[k][2];
        if (own2 > 0) {  // (not less than its own push along that push)
          const float along = (next[k][0] * need[k][0] + next[k][1] * need[k][1] + next[k][2] * need[k][2]) / own2;
          if (along < 1)
            for (int c = 0; c < 3; ++c) next[k][c] += (1 - along) * need[k][c];
        }
      }
      push.swap(next);
    }
    for (size_t k = 0; k < nv; ++k) {
      const float len = std::sqrt(push[k][0] * push[k][0] + push[k][1] * push[k][1] + push[k][2] * push[k][2]);
      if (len > 1e-5f) ++st.pushed, st.most = std::max(st.most, len);
      for (int c = 0; c < 3; ++c) s.verts[k].pos[c] += push[k][c];
    }
    // C) the skin's weights: a vertex bends as the body vertex under it does (with the CAW weights a stock body's
    // skin, weighted its own way, came through the clothes once posed). Kept as it was: a body bone the part has
    // no node for, or a palette that would outgrow the body's.
    const size_t blocks = s.weights.size();
    for (size_t k = 0; k < nv && blocks; ++k) {
      if (!skin[k]) continue;
      const auto& bs = body.meshes[skin[k]->ms];
      const size_t bi = skin[k]->vi;
      std::vector<std::pair<int, float>> inf;  // (part node, weight)
      bool ok = true;
      for (const auto& blk : bs.weights) {
        if (bi >= blk.size()) continue;
        const auto& w = blk[bi];
        const uint8_t slot = w.bones[0];
        if (slot == 255 || slot >= bs.palette.size() || bs.palette[slot] <= 0 || w.weight <= 0) continue;
        const size_t bn = size_t(bs.palette[slot] - 1);
        const auto f = bn < body.nodes.size() ? part_ix.find(body.nodes[bn].name) : part_ix.end();
        if (f == part_ix.end()) { ok = false; break; }
        inf.push_back({f->second, w.weight});
      }
      if (!ok || inf.empty()) continue;
      std::sort(inf.begin(), inf.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
      if (inf.size() > blocks) inf.resize(blocks);
      float total = 0;
      for (const auto& i : inf) total += i.second;
      std::vector<uint8_t> slots;
      for (const auto& i : inf) {
        const auto at = std::find(s.palette.begin(), s.palette.end(), i.first + 1);
        if (at != s.palette.end()) slots.push_back(uint8_t(at - s.palette.begin()));
        else if (s.palette.size() < pal_cap) slots.push_back(uint8_t(s.palette.size())), s.palette.push_back(i.first + 1);
        else { ok = false; break; }
      }
      if (!ok) continue;
      for (size_t j = 0; j < blocks; ++j) {
        if (k >= s.weights[j].size()) continue;
        auto& w = s.weights[j][k];
        w.bones[0] = j < slots.size() ? slots[j] : slots[0];  // (a spare influence: the first bone at weight 0)
        w.weight = j < inf.size() ? inf[j].second / total : 0.0f;
      }
      ++st.skinned;
    }
    st.verts += nv;
  }
  // the part's nodes as the body's (so the joined model binds them as the body does)
  for (auto& n : part.nodes)
    if (const auto f = body_ix.find(n.name); f != body_ix.end()) {
      const auto& b = body.nodes[size_t(f->second)];
      std::copy(b.t, b.t + 3, n.t), std::copy(b.r, b.r + 3, n.r);
    }
}

uint32_t Fnv(const std::string& s) {
  uint32_t h = 2166136261u;
  for (unsigned char c : s) h = (h ^ c) * 16777619u;
  return h;
}

}  // namespace

std::vector<Look> ReadLooks(const fs::path& file) {
  std::vector<Look> out;
  std::ifstream in(file, std::ios::binary);
  std::string raw;
  int no = 0;
  while (std::getline(in, raw)) {
    ++no;
    const std::string line = Trim(raw);
    if (line.empty() || line[0] == '#') continue;
    Look l;
    l.line_no = no, l.line = line;
    std::istringstream words(line);
    std::string w, bad;
    while (words >> w) {
      const size_t eq = w.find('=');
      const std::string k = w.substr(0, eq), v = eq == std::string::npos ? "" : w.substr(eq + 1);
      unsigned a = 0, b = 0, c = 0;
      float f[4] = {0, 0, 0, 1};
      if (k == "superstar" && std::sscanf(v.c_str(), "%u", &a) == 1) l.superstar = a;
      else if (k == "attire" && std::sscanf(v.c_str(), "%u", &a) == 1) l.attire = a;
      else if (k == "part" && std::sscanf(v.c_str(), "%u:%u", &a, &b) == 2) {
        Part p{a, b, {}};
        if (const size_t at = v.find('@'); at != std::string::npos) {  // (@RRGGBB,RRGGBB,...: the part's band colours)
          std::istringstream cs(v.substr(at + 1));
          for (std::string h; std::getline(cs, h, ',');) {
            unsigned rgb = 0;
            if (h.size() != 6 || std::sscanf(h.c_str(), "%x", &rgb) != 1) {
              bad += (bad.empty() ? "" : ", ") + w;
              break;
            }
            p.colours.push_back({uint8_t(rgb >> 16), uint8_t(rgb >> 8), uint8_t(rgb)});
          }
        }
        l.parts.push_back(std::move(p));
      }
      else if (k == "colour" && std::sscanf(v.c_str(), "%u,%u,%u", &a, &b, &c) == 3 && a < 256 && b < 256 && c < 256)
        l.colours.push_back({uint8_t(a), uint8_t(b), uint8_t(c)});
      else if (k == "nudge" && std::sscanf(v.c_str(), "%f,%f,%f,%f", &f[0], &f[1], &f[2], &f[3]) >= 3 && f[3] > 0.5f &&
               f[3] < 2.0f && std::fabs(f[0]) < 5 && std::fabs(f[1]) < 5 && std::fabs(f[2]) < 5)
        std::copy(f, f + 4, l.nudge);
      else bad += (bad.empty() ? "" : ", ") + w;
    }
    if (!bad.empty() || l.superstar < 100 || l.superstar > 321 || l.attire < 1 || l.attire > 4 || l.parts.empty()) {
      REXLOG_WARN("[svr2011] stock looks: looks.txt line {} left out (superstar=100-321, attire=1-4, part=<category>:"
                  "<record>{}): {}", no, bad.empty() ? "" : "; not understood: " + bad, line);
      continue;
    }
    out.push_back(std::move(l));
  }
  return out;
}

std::string FormatLook(const Look& l) {
  std::string s = "superstar=" + std::to_string(l.superstar) + " attire=" + std::to_string(l.attire);
  for (const auto& p : l.parts) {
    s += " part=" + std::to_string(p.category) + ":" + std::to_string(p.record);
    for (size_t i = 0; i < p.colours.size(); ++i) {
      char h[8];
      std::snprintf(h, sizeof h, "%02x%02x%02x", p.colours[i][0], p.colours[i][1], p.colours[i][2]);
      s += (i ? "," : "@") + std::string(h);
    }
  }
  for (const auto& c : l.colours)
    s += " colour=" + std::to_string(c[0]) + "," + std::to_string(c[1]) + "," + std::to_string(c[2]);
  if (l.nudge[0] || l.nudge[1] || l.nudge[2] || l.nudge[3] != 1) {
    char n[96];
    std::snprintf(n, sizeof n, " nudge=%.3f,%.3f,%.3f,%.3f", l.nudge[0], l.nudge[1], l.nudge[2], l.nudge[3]);
    s += n;
  }
  return s;
}

bool SaveLook(const fs::path& file, uint32_t superstar, uint32_t attire, const std::string& line) {
  std::vector<std::string> lines;
  bool put = false;
  {
    std::ifstream in(file, std::ios::binary);
    for (std::string raw; std::getline(in, raw);) {
      if (!raw.empty() && raw.back() == '\r') raw.pop_back();
      unsigned s = 0, a = 1;
      const std::string t = Trim(raw);
      bool same = false;
      if (!t.empty() && t[0] != '#') {
        std::istringstream words(t);
        for (std::string w; words >> w;) {
          if (w.rfind("superstar=", 0) == 0) std::sscanf(w.c_str() + 10, "%u", &s);
          if (w.rfind("attire=", 0) == 0) std::sscanf(w.c_str() + 7, "%u", &a);
        }
        same = s == superstar && a == attire;
      }
      if (!same) lines.push_back(raw);
      else if (!put && !line.empty()) lines.push_back(line), put = true;
    }
  }
  if (!put && !line.empty()) {
    if (lines.empty()) lines.push_back("# Stock looks: Create-a-Superstar parts on the game's own superstars (SUPERSTAR LOOKS page)");
    lines.push_back(line);
  }
  std::error_code ec;
  fs::create_directories(file.parent_path(), ec);
  const fs::path tmp = file.string() + ".tmp";
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    for (const auto& l : lines) out << l << "\n";
    if (!out) return false;
  }
  fs::rename(tmp, file, ec);
  return !ec;
}

// Parts that go on a stock superstar: the head's - hair, chin beards, hats, glasses, horns, headwear, piercings - with
// the head / face fit, and the body's - clothes with a model (trunks 29 and tights 30 are painted on the skin), a
// necklace, a belt - with the body fit (BodyFit). (A jacket has head bones: the head fit is for head parts only.)
static bool HeadPart(uint32_t category) {
  switch (category) {
    case 10: case 14: case 16: case 18: case 19: case 20: case 44: case 47: return true;
    default: return false;
  }
}
static bool BodyPart(uint32_t category) {
  return (category >= 21 && category <= 35 && category != 23 && category != 29 && category != 30) || category == 45 ||
         category == 48;
}

const char* PartNote(uint32_t category) {
  return BodyPart(category) ? "GOES ON OVER THE SUPERSTAR'S OWN GEAR - LOOSE PARTS DON'T SWAY" : "";
}

std::string PartNoteFor(const fs::path& pac_dir, uint32_t category, uint32_t record) {
  // (a clothing record mostly painted on the CAW's skin - a forearm wrap with a bit at the wrist, glove 28:5 - has
  // a model whose UVs are mostly on clear texels of every map: under 30% drawn, the page says little of it shows)
  if (!BodyPart(category)) return PartNote(category);
  Bytes rec;
  svrfmt::Model m;
  std::vector<Tga> cols, nrms;
  if (!MenuRecord(pac_dir, category, record, rec) || Le16(&rec[12]) == 0xFFFF ||
      !PartModel(pac_dir, category, Le16(&rec[12]), m) || !PartTextures(pac_dir, category, Le16(&rec[14]), cols, nrms))
    return PartNote(category);
  float drawn = 0, total = 0;
  for (const auto& s : m.meshes) {  // (each mesh on its best map, as BuildLook picks)
    float best = 0;
    for (size_t j = 0; j < cols.size() && j < 3; ++j) best = std::max(best, OnDrawn(cols[j], s.uvs));
    drawn += best * float(s.uvs.size()), total += float(s.uvs.size());
  }
  return total > 0 && drawn < 0.3f * total ? "MOSTLY PAINTED ON - LITTLE OF IT SHOWS" : PartNote(category);
}

bool PartUsable(const fs::path& pac_dir, uint32_t category, uint32_t record, std::string& why) {
  Bytes rec;
  if (!MenuRecord(pac_dir, category, record, rec)) return why = "NOT IN THIS GAME", false;
  const uint32_t model = Le16(&rec[12]);
  if (model == 0xFFFF) return why = "PAINTED ON THE CAW'S SKIN - CAN'T MOVE", false;
  if (!HeadPart(category) && !BodyPart(category)) return why = "NOT YET", false;
  svrfmt::Model m;
  if (!PartModel(pac_dir, category, model, m) || m.meshes.empty()) return why = "NO MODEL", false;
  return true;
}

const char* CategoryName(uint32_t c) {
  switch (c) {
    case 10: return "HAIR";
    case 12: return "SIDEBURNS";
    case 13: return "MOUSTACHE";
    case 14: return "CHIN BEARD";
    case 15: return "BEARD";
    case 16: return "HAT";
    case 17: return "MASK";
    case 18: return "GLASSES";
    case 19: return "HORNS";
    case 20: return "HEADWEAR";
    case 21: return "SHIRT";
    case 22: return "T-SHIRT";
    case 24: return "JACKET";
    case 25: return "SINGLET";
    case 26: return "ELBOW PADS";
    case 27: return "WRISTBANDS";
    case 28: return "GLOVES";
    case 29: return "TRUNKS";
    case 30: return "TIGHTS";
    case 31: return "SHORTS";
    case 32: return "PANTS";
    case 33: return "KNEE PADS";
    case 34: return "SOCKS";
    case 35: return "BOOTS";
    case 44: case 47: return "PIERCING";
    case 45: return "NECKLACE";
    case 48: return "BELT";
    default: return "";
  }
}

std::string LookId(const Look& l) {
  char n[40];
  std::snprintf(n, sizeof n, "%03u_a%u_%08x", l.superstar, l.attire, Fnv(l.line));
  return n;
}

std::vector<fs::path> LookSources(const fs::path& pac_dir, const Look& l) {
  std::set<std::string> eds = {"edit.pac", "ed04.pac"};
  for (const auto& p : l.parts) {
    eds.insert(EdPac(p.category));
    if (BodyPart(p.category)) eds.insert(EdPac(24));  // (the CAW skeleton for the body fit)
  }
  std::vector<fs::path> out;
  for (const auto& e : eds) out.push_back(pac_dir / "edit" / e);
  return out;
}

// On the face, not the crown (BuildLook's box fit): chin beards, glasses, piercings.
static bool FacePart(uint32_t category) { return category == 14 || category == 18 || category == 44 || category == 47; }

bool BuildLook(const fs::path& pac_dir, const Bytes& emd, const Look& l, Bytes& out, std::string& why) {
  std::vector<svrfmt::PachEntry> kids;
  if (!svrfmt::PachRead(emd, kids)) return why = "the attire's model entry is not a PACH", false;
  const auto kid = [&](uint32_t id) {
    return std::find_if(kids.begin(), kids.end(), [&](const auto& k) { return k.id == id; });
  };
  const auto body_it = kid(0);
  svrfmt::Model body;
  if (body_it == kids.end() || !svrfmt::JboyRead(svrfmt::Unpack(body_it->data), body))
    return why = "the attire has no body model (0x0)", false;
  const bool packed = svrfmt::IsBpe(body_it->data);  // (the children are stored as the body is)
  // the head fit: the CAW template head (ed04 M000) onto this body's
  float pc[3] = {}, ps[3] = {}, scale = 1;
  // (face parts - chin beards, glasses, piercings: x / z as the crown fit, y from the crown down to the chin - the
  // bottom of the jaw's points (d_kuchi) - so a beard sits on the jaw however long the face is. The atama box's
  // bottom is no chin: stock bodies weight the neck's top to atama, the template doesn't)
  float ky = 1;
  bool fit = false, box_fit = false;
  {
    std::vector<std::array<float, 3>> sp, cp, sj, cj;
    BonePoints(body, "atama", sp);
    BonePoints(body, "d_kuchi", sj), BonePoints(body, "d_kuchi_01", sj);
    svrfmt::Model tmpl;
    if (PartModel(pac_dir, 4, 0, tmpl)) BonePoints(tmpl, "atama", cp), BonePoints(tmpl, "d_kuchi", cj), BonePoints(tmpl, "d_kuchi_01", cj);
    const Box s = BoxOf(sp), c = BoxOf(cp), js = BoxOf(sj), jc = BoxOf(cj);
    if (s.ok && c.ok && c.hi[0] > c.lo[0] && c.hi[2] > c.lo[2]) {
      scale = ((s.hi[0] - s.lo[0]) / (c.hi[0] - c.lo[0]) + (s.hi[2] - s.lo[2]) / (c.hi[2] - c.lo[2])) / 2 * l.nudge[3];
      // (-Y up: the top of the head is the smallest y)
      pc[0] = (c.lo[0] + c.hi[0]) / 2, pc[1] = c.lo[1], pc[2] = (c.lo[2] + c.hi[2]) / 2;
      ps[0] = (s.lo[0] + s.hi[0]) / 2 + l.nudge[0], ps[1] = s.lo[1] + l.nudge[1], ps[2] = (s.lo[2] + s.hi[2]) / 2 + l.nudge[2];
      fit = scale > 0.5f && scale < 2.0f;
      if (fit && js.ok && jc.ok && jc.hi[1] > c.lo[1]) {
        ky = (js.hi[1] - s.lo[1]) / (jc.hi[1] - c.lo[1]) * l.nudge[3];
        box_fit = ky > 0.5f && ky < 2.0f;
      }
    }
    if (!fit) REXLOG_WARN("[svr2011] stock looks: {}: no head fit (heads not found) - parts as the CAW template's", LookId(l));
  }
  // the model the parts go into: the attire's own 0x2710 (its hair / beard), else a new one
  svrfmt::Model joined;
  bool have = false;
  if (const auto h = kid(kHairModel); h != kids.end()) have = svrfmt::JboyRead(svrfmt::Unpack(h->data), joined);
  std::vector<svrfmt::BundleTexture> added;
  svrfmt::Model skel;  // (the CAW skeleton, loaded for the first clothing part)
  BodyFitStats body_fit;
  for (size_t pi = 0; pi < l.parts.size(); ++pi) {
    const Part& p = l.parts[pi];
    Bytes rec;
    if (!MenuRecord(pac_dir, p.category, p.record, rec))
      return why = "no record " + std::to_string(p.record) + " in category " + std::to_string(p.category), false;
    const uint32_t model_ix = Le16(&rec[12]), tex_ix = Le16(&rec[14]);
    if (!HeadPart(p.category) && !BodyPart(p.category))
      return why = "category " + std::to_string(p.category) + " (" + CategoryName(p.category) + ") record " +
                   std::to_string(p.record) + ": not yet - only head parts and clothes go on a stock superstar", false;
    svrfmt::Model part;
    if (model_ix == 0xFFFF || !PartModel(pac_dir, p.category, model_ix, part))
      return why = "category " + std::to_string(p.category) + " record " + std::to_string(p.record) +
                   " has no model (a texture-only part can't go on a stock model)", false;
    if (BodyPart(p.category)) {  // (clothes: onto this body - the CAW skeleton for a part with no node table)
      if (skel.nodes.empty() && !PartModel(pac_dir, 24, 0, skel))
        return why = "no CAW skeleton (ed24 M000) for the body fit", false;
      BodyFit(part, body, skel, body_fit);
    }
    std::vector<Tga> cols, nrms;
    if (!PartTextures(pac_dir, p.category, tex_ix, cols, nrms))
      return why = "category " + std::to_string(p.category) + " record " + std::to_string(p.record) + ": no texture", false;
    if (!have) {  // (a new 0x2710: the part's header and group, named as the stock ones)
      joined = svrfmt::Model{};
      joined.header = part.header, joined.group = part.group, joined.name = "hair";
      have = true;
    }
    // its textures: per material 9 / 10 / 11 (entry order), "lk<part>_<k>" and "_n"
    const std::string pre = "lk" + std::to_string(pi) + "_";
    std::vector<int> dslot(3, -1), nslot(3, -1);
    const auto& colours = p.colours.empty() ? l.colours : p.colours;
    for (size_t k = 0; k < cols.size() && k < 3; ++k) {
      added.push_back({pre + std::to_string(k), "dds", TgaDds(cols[k], &rec[0], colours, false)});
      dslot[k] = svrfmt::TextureSlot(joined, added.back().name);
      if (k < nrms.size()) {
        added.push_back({pre + std::to_string(k) + "_n", "dds", TgaDds(nrms[k], &rec[0], l.colours, true)});
        nslot[k] = svrfmt::TextureSlot(joined, added.back().name);
      }
    }
    bool head = false;  // (a head category's part with head bones: the head / face fit)
    for (const auto& s : part.meshes)
      for (int32_t q : s.palette)
        if (HeadPart(p.category))
        if (q > 0 && size_t(q - 1) < part.nodes.size() && part.nodes[size_t(q - 1)].name == "atama") head = true;
    for (auto s : part.meshes) {
      for (auto& q : s.palette)
        if (q > 0) q = JoinNode(joined, part, q - 1) + 1;
      size_t k = size_t(std::clamp<int>(int(s.material) - 9, 0, 2));
      if (BodyPart(p.category) && cols.size() > 1) {  // (clothes: the map the mesh's UVs are drawn on)
        float best = -1;
        for (size_t j = 0; j < cols.size() && j < 3; ++j)
          if (const float f = OnDrawn(cols[j], s.uvs); f > best) best = f, k = j;
      }
      const int d = dslot[k] >= 0 ? dslot[k] : dslot[0], n = nslot[k] >= 0 ? nslot[k] : nslot[0];
      for (auto& prm : s.params) {
        if (prm.value.size() < 4) continue;
        if (prm.type == 0x0f && (prm.name == "texDiffuse" || prm.name == "texSpecularMap")) svrfmt::PutBe32(prm.value.data(), uint32_t(d));
        else if (prm.type == 0x0f && prm.name == "texNormal") svrfmt::PutBe32(prm.value.data(), uint32_t(n));
        else if (prm.name == "g_fSpecularLev") svrfmt::PutBeF(prm.value.data(), 0.0f);
      }
      if (head && box_fit && FacePart(p.category))
        for (auto& v : s.verts)
          for (int c = 0; c < 3; ++c) v.pos[c] = (v.pos[c] - pc[c]) * (c == 1 ? ky : scale) + ps[c];
      else if (fit && head)
        for (auto& v : s.verts)
          for (int c = 0; c < 3; ++c) v.pos[c] = (v.pos[c] - pc[c]) * scale + ps[c];
      svrfmt::Bound(s);
      s.material = uint32_t(joined.meshes.size());
      joined.meshes.push_back(std::move(s));
    }
  }
  // the textures into the bundle that has "normal" (the body's)
  bool put = false;
  for (auto& k : kids) {
    const Bytes raw = svrfmt::Unpack(k.data);
    std::vector<svrfmt::BundleTexture> texs;
    if (!svrfmt::IsTextureBundle(raw) || !svrfmt::BundleRead(raw, texs) ||
        std::none_of(texs.begin(), texs.end(), [](const auto& t) { return t.name == "normal"; }))
      continue;
    texs.erase(std::remove_if(texs.begin(), texs.end(), [](const auto& t) { return t.name.rfind("lk", 0) == 0; }),
               texs.end());
    texs.insert(texs.end(), added.begin(), added.end());
    const Bytes nb = svrfmt::BundleWrite(texs);
    k.data = svrfmt::IsBpe(k.data) ? svrfmt::BpeEncode(nb) : nb;
    put = true;
    break;
  }
  if (!put) return why = "the attire has no texture bundle with \"normal\"", false;
  const Bytes jb = svrfmt::JboyWrite(joined);
  const Bytes stored = packed ? svrfmt::BpeEncode(jb) : jb;
  if (const auto h = kid(kHairModel); h != kids.end()) h->data = stored;
  else kids.push_back({kHairModel, stored});
  std::sort(kids.begin(), kids.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
  out = svrfmt::PachWrite(kids);
  REXLOG_INFO("[svr2011] stock looks: {}: {} part(s), {} meshes in the 0x2710 model, {} textures{}{}{}", LookId(l),
              l.parts.size(), joined.meshes.size(), added.size(),
              fit ? fmt::format(", head fit x{:.3f} by ({:.2f}, {:.2f}, {:.2f})", scale, ps[0] - pc[0], ps[1] - pc[1],
                                ps[2] - pc[2])
                  : std::string(),
              box_fit && std::any_of(l.parts.begin(), l.parts.end(), [](const Part& p) { return FacePart(p.category); })
                  ? fmt::format(", face fit: crown to chin y x{:.3f}", ky)
                  : std::string(),
              body_fit.verts ? fmt::format(", body fit: {} of {} clothing vertices pushed out of the body (at most {:.3f}), "
                                           "{} bend with the body's skin",
                                           body_fit.pushed, body_fit.verts, body_fit.most, body_fit.skinned)
                             : std::string());
  return true;
}

}  // namespace svr2011::stock_looks
