// The computer's way finding in the backstage rooms of HCTP and SYM: a grid as big as the room (way_grid.cpp).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

struct PPCContext;

namespace svr2011 {

// How many squares of the size 2011's own backstage has (350 x 195 in 40 x 22: 8.75 x 8.86) lie from here to there. No larger ones: he wouldn't
// get through a door. A square's place is kept in a signed byte: under 127.
inline int WaySquares(float from, float to) { return std::clamp(int(std::ceil((to - from) / 8.75f)), 1, 120); }

// The men are in that room of the row's world now, and its collision is the only one in (hctp/world.cpp, at the end of a change). Any thread; the
// grid follows at its next step.
void WayGridRoom(int number);

// The rooms' areas in a room mod's folder (their 'room' lines, and 15 more to each side): x, z of two corners.
struct WayGridArea {
  int number = 0;
  float at[4] = {};
};
std::vector<WayGridArea> WayGridAreas(const std::string& dir);
// A grid laid over another rectangle (x, z of two corners), its squares fresh; its walls are the caller's. squares: it has memory for so many. False: too few.
bool WayGridOver(PPCContext& ctx, uint8_t* base, uint32_t grid, uint32_t squares, const float (&at)[4]);

// While it lives, the stage's collision asked for on this thread (sub_821874C8) is only the triangles first..last of `trip`: for the marking of a
// grid's walls, which reads nothing of it but the list and its length (sub_8281E540). The marking doesn't see that a room was taken out:
// hctp/world.cpp lifts its triangles by two words (+12, +28) that the inverse used there (sub_8216A5A0) never reads.
// (scratch: 192 bytes of guest memory, the caller's stack)
class WayGridWalls {
 public:
  WayGridWalls(uint8_t* base, uint32_t trip, uint32_t first, uint32_t last, uint32_t scratch);
  ~WayGridWalls();
  WayGridWalls(const WayGridWalls&) = delete;
  WayGridWalls& operator=(const WayGridWalls&) = delete;
  static uint32_t Now();  // (what the hook of sub_821874C8 answers; 0: nothing special)

 private:
  uint32_t was;
};

}  // namespace svr2011
