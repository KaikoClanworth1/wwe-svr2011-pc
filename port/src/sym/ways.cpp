// SYM's COM ways: a rule for each room that has areas (Get3DObj2Area 0x1ec430; Stage23Moves 0x235ad0, 25 0x235d30, 26 0x235e20,
// 27 0x235ed0, 29 0x235fe0): from the area he is in and his opponent's to the next place to walk to. The other rooms have none
// (StageANY). follow.cpp asks before it looks for a way of its own; it does the walking, the climbs and what it learns from the men.
// Left out: the special referee, whom SYM keeps 60 off the track.
// (Written, not built.)
#include "sym/sym.h"

namespace svr2011::sym {

bool SymZero(float* x, float* z) {
  const auto it = g_cam_params.find(Cur().number ? Cur().number : HctpRoom());
  if (it == g_cam_params.end() || !it->second.has_zero) return false;
  *x = it->second.zero[0], *z = it->second.zero[1];
  return true;
}

namespace {

struct Place { float x = 0, y = 0, z = 0; };  // (in SYM's places)

int AreaOf(int room, const Place& p) {
  switch (room) {
    case 23: return p.y > -1.0f ? 20 : p.x < -10.0f ? 19 : 21;               // track, platform, in the train
    case 25: return p.z > 0.0f ? 22 : 23;
    case 26: return p.x < -60.0f ? 27 : p.x > 60.0f ? 26 : p.z > 140.0f ? 25 : 24;
    case 27: return p.x > 30.0f ? 28 : 29;
    case 29:                                                                 // the gallery's three sides, the stairs, the pit
      return p.z > 30.0f ? 31 : p.x < -60.0f ? 32 : p.x > 60.0f ? 30 : p.y < -1.0f ? 33 : 34;
    default: return 0;
  }
}

constexpr float kDoorsAt[] = {-12.5f, 42.5f, 97.5f}, kDoorHalf = 4.0f;  // ([G] SYM: within 1.5 of its middle; the port's man stops up to 3 before his place)
// Who is at a door's line stays so until he is kLeaves off it. (OURS, for the port's walk: SYM's man turns where he stands, this one in a bow. He met
// the line at its edge, went on across it while he turned to the train, was off it, turned back, and so on: 12 times in 4 seconds, then stuck
// [the user's m25 game, 09:24:01-04, z -401 to -409]. Wider than that a leaf is before him: the doorway is 7 to each side of its middle.)
constexpr float kLeaves = 6.5f;
uint32_t g_on_line[8];
const AtMatchStart g_fresh_line([] { std::fill(std::begin(g_on_line), std::end(g_on_line), 0u); });
bool AtTrainDoor(uint8_t* base, uint32_t f, float z) {
  int i = 0;
  while (i < 8 && RoomChar(base, uint32_t(i)) != f) ++i;
  if (i == 8) return false;
  const float half = g_on_line[i] == f ? kLeaves : kDoorHalf;
  const bool at = TrainDoorsOpen() && std::any_of(std::begin(kDoorsAt), std::end(kDoorsAt), [&](float d) { return std::fabs(z - d) < half; });
  g_on_line[i] = at ? f : 0;
  return at;
}

// -> 0 no way of its own, 1 only when he can't walk straight to him, 2 always
int Next(uint8_t* base, uint32_t f, int room, const Place& me, const Place& him, Place* to, bool* climb) {
  const int a = AreaOf(room, me), b = AreaOf(room, him);
  constexpr Place kStairsUp = {-40, 0, 50}, kStairsDown = {-40, 0, -90}, kRight = {90, 0, 50}, kLeft = {-100, 0, 50}, kLadder = {50, 0, -63};
  if (a == b) return 0;
  *to = him;
  switch (room) {
    case 23:
      if (a == 20) {  // (on the track; up the platform's edge by the walls that can be climbed)
        if (b == 21) return *to = me, to->z = -50.0f, 2;
        return 0;
      }
      if (b == 20) return to->z = me.z, 1;
      *to = me;
      if (AtTrainDoor(base, f, me.z)) to->x = a == 19 ? 30.0f : -30.0f;
      else to->z = 43.0f;
      return 2;
    case 25: return to->x = me.x, 1;
    case 26:
      if ((a >= 26) == (b >= 26)) return 0;
      return to->x = 0.0f, 1;
    case 27:
      if (a == 28) to->z = me.z;
      else if (him.z >= 10.0f) to->z = 0.0f;
      return 1;
    case 29: {
      const bool stairs = me.x > -50.0f && me.x < -15.0f;
      switch (a) {
        case 32: *to = me.z > 30.0f ? kStairsUp : kLeft; break;
        case 30:
          if (b == 34) return 0;  // (straight at him: over the rail)
          *to = me.z > 30.0f ? kStairsUp : kRight;
          break;
        case 31:
          if (b == 34 || b == 33) *to = stairs ? kStairsDown : kStairsUp;
          else if (b == 30 && me.x < 70.0f) *to = kRight;
          else if (b == 32 && me.x > -70.0f) *to = kLeft;
          break;
        case 33: *to = b == 34 ? kStairsDown : kStairsUp; break;
        case 34:
          if (b == 30) *to = kLadder, *climb = true;
          else *to = stairs ? kStairsUp : kStairsDown;
          break;
      }
      return 1;
    }
  }
  return 0;
}

}  // namespace

bool ComWay(uint8_t* base, uint32_t f, uint32_t o, bool clear, WayTo& way) {
  float x0 = 0, z0 = 0;
  const int room = (Cur().number ? Cur().number : HctpRoom()) - 100;
  if (room < 23 || room > 29 || !SymZero(&x0, &z0)) return false;
  // (the port's rooms are SYM's turned half round)
  const auto at = [&](uint32_t m) { return Place{x0 - RdF(base + m + 288), RdF(base + m + 292), z0 - RdF(base + m + 296)}; };
  Place to;
  bool climb = false;
  const int how = Next(base, f, room, at(f), at(o), &to, &climb);
  if (!how || (how == 1 && clear)) return false;
  way = {x0 - to.x, z0 - to.z, climb};
  return true;
}

}  // namespace svr2011::sym
