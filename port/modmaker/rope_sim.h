// The ring's ropes in the entrance viewer (full_preview.cpp): they give way where the entrant leans on them, steps
// through or climbs, and swing back. A viewer's own motion, not the game's rope code: each rope is a string of 25
// points held at both ends - where the rope models' (960-963, 900-911) own bones and their rings of vertices are,
// 2.375 units apart - pushed out of the way by capsules along the entrant's bones. A rope stretched too far lets go
// of what stretches it. editor::SetRopeBend draws them.
//
// Space: the arena's (+y down, 1 unit = 10 cm), the ring in the middle, its mat at y -12.
#pragma once
#include <functional>
#include <vector>

namespace ropes {

constexpr int kSides = 4;    // 962 (z -28.5), 961 (x -28.5), 960 (z +28.5), 963 (x +28.5): editor.cpp's kSideRope
constexpr int kHeights = 3;  // 0 the bottom rope
constexpr int kNodes = 25;
constexpr float kHalf = 28.5f, kSpacing = 2 * kHalf / (kNodes - 1);
constexpr float kLowY = -15.4f, kGap = 4.2f;  // (the bottom rope's y, the next one's distance: the game's own)

// A part of a body: a segment with a radius. The same part keeps its place in the list from step to step.
struct Capsule {
  float a[3], b[3], r;
};
struct Bend {
  int side, height;
  float most;  // how far the rope was pushed out, units
  float key;   // where on the timeline
};

class Sim {
 public:
  void Reset();
  // 1/60 s on, the bodies having come to `to` (from the last step's place; as many parts as then, else they start here).
  void Step(const std::vector<Capsule>& to, float key);
  // Each point's shift from its rest, in the arena's space: [side][height][node][x y z 0].
  const float* Offsets() const { return &out_[0][0][0][0]; }
  bool Moving() const;
  // Each time a rope was pushed 0.5 units or more and came back (a log line for the picture tests).
  std::function<void(const Bend&)> on_bend;

 private:
  struct P {
    float o = 0, y = 0;  // the shift: out from the ring, and down
  };
  struct Rope {
    P at[kNodes], v[kNodes];
    float most = 0, most_key = 0;
  };
  struct Touch {
    bool on = false, let_go = false;
    float n[2] = {0, 0};  // which way the part pushes the rope
  };
  void Contact(Rope& r, int side, int height, const Capsule& c, Touch& t);
  Rope rope_[kSides][kHeights];
  std::vector<Capsule> last_;
  std::vector<Touch> touch_;  // [part][side][height]
  float out_[kSides][kHeights][kNodes][4] = {};
};

}  // namespace ropes
