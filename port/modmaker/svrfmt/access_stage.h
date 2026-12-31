// A ring arena with one backstage room, or all of a world's, in its file, for backstage access from ring matches (docs/BACKSTAGE_ACCESS.md). The game makes it
// itself from the player's own two files (src/access_file.cpp); tools/hctp/access_stage.py is the same thing as a tool, and the first.
#pragma once
#include <string>
#include <utility>
#include <vector>

#include "bytes.h"

namespace svrfmt {

struct AccessRoom {
  std::vector<std::pair<uint32_t, uint32_t>> models = {{0, 19}};  // from .. to in its own file, a pair for each room
  int triangles = -1;  // the last triangle of the collision that is taken (-1: all the file has): one room alone must be the first of its file
};

struct AccessResult {
  std::vector<std::pair<uint32_t, uint32_t>> numbers;  // each model's number in its own file, and in the new one
  uint32_t models = 0, textures = 0, renamed = 0;
  std::vector<std::string> lost;  // textures its models name and its file doesn't have
};

// false: `why` says it in a few words (for the log).
bool AccessMerge(const Bytes& arena, const Bytes& room, const AccessRoom& r, Bytes& out, AccessResult& result, std::string& why);

// The arena's own stage collision (996): corner triples, far dummies left out. Empty: not there.
struct StageTriangle {
  float at[3][3];
};
std::vector<StageTriangle> StageTriangles(const Bytes& arena);
// The highest flat floor under / over (x, z) - y down. false: none.
bool FloorAt(const std::vector<StageTriangle>& t, float x, float z, float& y);

}  // namespace svrfmt
