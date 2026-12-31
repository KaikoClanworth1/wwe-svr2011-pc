// svrfmt/object_reduce.h
#include "object_reduce.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>

namespace svrfmt {

size_t ReduceModel(Model& model, size_t keep) {
  size_t total = 0;
  for (const Mesh& m : model.meshes) total += m.verts.size();
  if (!keep || total <= keep) return total;
  const double ratio = double(keep) / double(total);
  size_t after = 0;
  for (Mesh& m : model.meshes) {
    const size_t nv = m.verts.size();
    const bool ok = nv >= 24 && m.uvs.size() == nv && m.weights.size() <= 1 && (m.weights.empty() || m.weights[0].size() == nv) && !m.strips.empty();
    if (!ok) { after += nv; continue; }
    std::vector<std::array<double, 3>> pos(nv), nrm(nv);
    std::vector<std::array<double, 2>> uv(nv);
    std::vector<int> bone(nv, 0);
    using Key = std::tuple<double, double, double, double, double, double, double, double>;
    std::map<Key, size_t> was;  // (a kept vertex is one of these, unchanged: its colour is found again by it)
    for (size_t k = 0; k < nv; ++k) {
      const Vertex& v = m.verts[k];
      pos[k] = {v.pos[0], v.pos[1], v.pos[2]}, nrm[k] = {v.normal[0], v.normal[1], v.normal[2]}, uv[k] = {m.uvs[k][0], m.uvs[k][1]};
      if (!m.weights.empty()) bone[k] = m.weights[0][k].bones[0];
      was.emplace(Key{pos[k][0], pos[k][1], pos[k][2], nrm[k][0], nrm[k][1], nrm[k][2], uv[k][0], uv[k][1]}, k);
    }
    std::vector<std::array<int, 3>> tris;
    bool plain = true;
    for (const Strip& s : m.strips) {
      plain = plain && s.prim == 6;
      for (const auto& t : StripToTriangles(s.indices))
        if (t[0] != t[1] && t[1] != t[2] && t[0] != t[2]) tris.push_back({t[0], t[1], t[2]});
    }
    if (!plain || tris.empty()) { after += nv; continue; }
    const int left = ReduceObjectMesh(pos, nrm, uv, bone, tris, std::max(24, int(std::lround(double(nv) * ratio))));
    if (left <= 0 || size_t(left) >= nv || size_t(left) > 65535 || tris.empty()) { after += nv; continue; }
    std::vector<Vertex> verts(size_t(left), Vertex{});
    std::vector<std::array<float, 2>> uvs(static_cast<size_t>(left));
    std::vector<Weight> block(static_cast<size_t>(left));
    float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
    for (size_t k = 0; k < size_t(left); ++k) {
      Vertex& v = verts[k];
      for (int i = 0; i < 3; ++i) v.pos[i] = float(pos[k][size_t(i)]), v.normal[i] = float(nrm[k][size_t(i)]), lo[i] = std::min(lo[i], v.pos[i]), hi[i] = std::max(hi[i], v.pos[i]);
      const auto it = was.find(Key{pos[k][0], pos[k][1], pos[k][2], nrm[k][0], nrm[k][1], nrm[k][2], uv[k][0], uv[k][1]});
      v.color = it != was.end() ? m.verts[it->second].color : 0xFFFFFFFFu;
      uvs[k] = {float(uv[k][0]), float(uv[k][1])};
      block[k] = Weight{{uint8_t(std::clamp(bone[k], 0, 254)), 255, 255, 255}, 1.0f};
    }
    std::vector<std::array<uint16_t, 3>> t16;
    for (const auto& t : tris) t16.push_back({uint16_t(t[0]), uint16_t(t[1]), uint16_t(t[2])});
    m.verts = std::move(verts), m.uvs = std::move(uvs);
    if (!m.weights.empty()) m.weights.assign(1, std::move(block));
    m.strips.assign(1, Strip{6, TrianglesToStrip(t16)});
    float r = 0;  // (the mesh's sphere: the game leaves out what is outside it)
    for (int i = 0; i < 3; ++i) m.sphere[size_t(i)] = (lo[i] + hi[i]) / 2;
    for (const Vertex& v : m.verts) r = std::max(r, std::hypot(v.pos[0] - m.sphere[0], v.pos[1] - m.sphere[1], v.pos[2] - m.sphere[2]));
    m.sphere[3] = r;
    after += m.verts.size();
  }
  return after;
}

}  // namespace svrfmt
