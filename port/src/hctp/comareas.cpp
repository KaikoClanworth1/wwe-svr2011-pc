// HCTP rooms: the computer's way to his opponent by HCTP's own map of the room (audit row ALL-41; re_play_rules.md 4.1 [C]): the room is laid out in
// areas, each with a cost and the areas it leads to; he goes from area to area, the cheapest way. High places are dear (walkway 10, cars and crate 20,
// the cage 100), so he goes up only where the graph links a low area to a high one and the way on the ground isn't cheaper.
// hctp.txt, a line an area, in the room it belongs to: comarea <index> <cost> <x0> <y0> <z0> <x1> <y1> <z1> <index of a linked area> ..
// (its box, y down as everywhere). An area whose cost is 0 or less is left out [C]. A room without such lines (an older package): the ways learned from
// the men, as before.
// OURS: he cuts corners where he can walk straight to an area further along; down from a high place he takes the learned ways, the ladder or the edge
// (follow.cpp), as the areas don't say how one gets down; and where he got nowhere this way he has the learned ways for a while.
// (Written, not built, not played.) SVR2011_TEST_HCTP_AREAS=0 turns it off.
#include "hctp/hctp.h"

#include <algorithm>
#include <cstdlib>
#include <limits>

namespace svr2011::hctp {

namespace {

constexpr float kStep = 8.0f;     // (more than this between two areas' floors: up or down, not along)

int Slab(float v, float a, float b) { return v < a ? -1 : v > b ? 1 : 0; }

// The area a man at (x, y, z) is in: the box he stands in, of several the one whose middle is nearest; else the nearest box at his height. -1: no map.
int AreaAt(const std::vector<ComArea>& all, float x, float y, float z) {
  int best = -1;
  float least = std::numeric_limits<float>::max();
  for (size_t k = 0; k < all.size(); ++k) {
    const ComArea& a = all[k];
    if (a.cost <= 0.0f) continue;
    const float to[3] = {std::clamp(x, a.lo[0], a.hi[0]) - x, std::clamp(y, a.lo[1], a.hi[1]) - y, std::clamp(z, a.lo[2], a.hi[2]) - z};
    const bool in = !Slab(x, a.lo[0], a.hi[0]) && !Slab(y, a.lo[1], a.hi[1]) && !Slab(z, a.lo[2], a.hi[2]);
    const float mx = (a.lo[0] + a.hi[0]) / 2 - x, mz = (a.lo[2] + a.hi[2]) / 2 - z;
    // (a miss in height counts four times: the walkway's area is not the one below it)
    const float miss = in ? (mx * mx + mz * mz) * 1.0e-6f : 1.0f + to[0] * to[0] + 16.0f * to[1] * to[1] + to[2] * to[2];
    if (miss < least) least = miss, best = int(k);
  }
  return best;
}

}  // namespace

// false: no way from here by the map, or he is in his opponent's area already.
bool AreaWay(PPCContext& ctx, uint8_t* base, float x, float y, float z, float ox, float oy, float oz, WayTo& to) {
  static const bool off = [] { const char* const t = std::getenv("SVR2011_TEST_HCTP_AREAS"); return t && *t == '0'; }();
  const std::vector<ComArea>& all = Cur().com_areas;
  if (off || all.size() < 2) return false;
  const int a = AreaAt(all, x, y, z), b = AreaAt(all, ox, oy, oz);
  if (a < 0 || b < 0 || a == b) return false;
  // (from his opponent's area back: what each area costs from there on, and which comes next. The same order of the areas on every machine)
  const size_t n = all.size();
  std::vector<float> cost(n, std::numeric_limits<float>::max());
  std::vector<int> next(n, -1);
  std::vector<char> done(n, 0);
  cost[size_t(b)] = 0.0f;
  for (;;) {
    int at = -1;
    for (size_t k = 0; k < n; ++k)
      if (!done[k] && cost[k] < std::numeric_limits<float>::max() && (at < 0 || cost[k] < cost[size_t(at)])) at = int(k);
    if (at < 0 || at == a) break;
    done[size_t(at)] = 1;
    const float through = cost[size_t(at)] + all[size_t(at)].cost;  // (what it costs to be led into it)
    for (size_t k = 0; k < n; ++k) {
      if (done[k] || all[k].cost <= 0.0f || through >= cost[k]) continue;
      if (std::find(all[k].links.begin(), all[k].links.end(), all[size_t(at)].index) == all[k].links.end()) continue;
      cost[k] = through, next[k] = at;
    }
  }
  int k = next[size_t(a)];
  if (k < 0) return false;
  const auto mid = [&](int i, int c) { return (all[size_t(i)].lo[c] + all[size_t(i)].hi[c]) / 2; };
  const auto floor = [&](int i) { return all[size_t(i)].hi[1]; };
  const float rise = y - floor(k);  // (y goes down)
  if (rise < -kStep) return false;  // (down: the ladder, the edge or a learned way)
  to = {mid(k, 0), mid(k, 2), rise > kStep};
  if (to.climb) return true;
  // (along: as far as he can walk straight)
  for (int j = k, steps = 0; j >= 0 && steps < 6; j = next[size_t(j)], ++steps) {
    if (std::fabs(floor(j) - y) > kStep || (j != k && !ComClear(ctx, base, x, y, z, mid(j, 0), floor(j), mid(j, 2)))) break;
    to.x = mid(j, 0), to.z = mid(j, 2);
  }
  return true;
}

void ComAreaLineRead(std::istringstream& in) {
  ComArea a;
  in >> a.index >> a.cost;
  float p[6] = {};
  for (float& v : p) in >> v;
  if (!in) return;
  for (int c = 0; c < 3; ++c) a.lo[c] = std::min(p[c], p[c + 3]), a.hi[c] = std::max(p[c], p[c + 3]);
  for (int l; in >> l;) a.links.push_back(l);
  Cur().com_areas.push_back(std::move(a));
}

}  // namespace svr2011::hctp
