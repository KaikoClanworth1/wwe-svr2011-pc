// Fewer vertices for an object's model (a weapon, an arena's own announce table): the superstar builder's reducer
// (char_fbx.cpp Decimate - quadric edge collapses that keep UV seams and open edges, refuse a flipped triangle and
// leave a merge across two bones for last) on a plain model's meshes. A kept vertex is one of the model's own, with its
// own picture place, normal, colour and bone.
#pragma once
#include <array>
#include <vector>

#include "jboy.h"

namespace svrfmt {

// One mesh in the reducer's form (char_fbx.cpp). bone: one a vertex. Returns the vertices left.
int ReduceObjectMesh(std::vector<std::array<double, 3>>& pos, std::vector<std::array<double, 3>>& nrm, std::vector<std::array<double, 2>>& uv,
                     std::vector<int>& bone, std::vector<std::array<int, 3>>& tris, int keep);

// The model's meshes cut to about `keep` vertices together, each by its share. Meshes it can't take (several
// influences a vertex, more than one picture place a vertex, no triangles) stay as they are. Returns the vertices
// the model has after.
size_t ReduceModel(Model& model, size_t keep);

}  // namespace svrfmt
