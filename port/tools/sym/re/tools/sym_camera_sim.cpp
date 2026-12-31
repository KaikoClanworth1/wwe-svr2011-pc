// SYM's match cameras (src/sym/sym_camera.cpp) on men standing still, against the port's first rule (exe_s3): per room, one
// table. clang++ -O2 -std=c++20 -I port/src sym_camera_sim.cpp port/src/sym/sym_camera.cpp
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "sym/sym_camera.h"
using namespace svr2011::sym;
struct R { int no; const char* name; bool turns; float p[3]; float at[3]; };  // point; a place on the floor
static CamMan Man(float x, float y, float z) {
  CamMan m;
  m.root[0] = m.head[0] = x, m.root[2] = m.head[2] = z, m.root[1] = y - 10, m.head[1] = y - 19;
  for (int s = 0; s < 2; ++s) m.toe[s][0] = x + (s ? 2.f : -2.f), m.toe[s][1] = y - 1, m.toe[s][2] = z;
  return m;
}
int main() {
  const R rooms[] = {{120, "Corridor", true, {0, 0, 0}, {0, 0, -165}},   {122, "Plaza", true, {-150, -30, 500}, {0, 0, 80}},
                     {123, "Station", true, {400, 0, 400}, {0, 0, 0}},   {124, "Times Square", true, {-60, 0, 600}, {0, 0, 0}},
                     {125, "The World", true, {0, 15, 500}, {0, 0, 0}},  {126, "Parking", true, {-350, 120, 500}, {0, 0, 0}},
                     {132, "VIP Room", true, {-7, 80, 600}, {0, 0, 0}},  {138, "Plaza B", true, {-80, 0, 631}, {0, 0, 0}},
                     {127, "fixed: 127 128 129 133", false, {0, 0, 0}, {0, 0, 0}}};
  std::puts("room | men apart | how | SYM: eye to the men's middle, eye height, looks down (picture's middle), spread x / y in our picture's half | first rule: distance");
  for (const R& r : rooms)
    for (float s : {25.f, 60.f, 100.f, 200.f, 300.f})
      for (int way = 0; way < (s > 25 ? 3 : 1); ++way) {   // side by side, one behind the other, aslant
        const float a = way == 0 ? 0 : way == 1 ? 1.5708f : 0.785f, dx = s / 2 * std::cos(a), dz = s / 2 * std::sin(a);
        std::vector<CamMan> men;
        for (int k : {-1, 1}) {
          float x = r.at[0] + k * dx, z = r.at[2] + k * dz;
          if (r.no == 120) {                                // (round the ring, by the chord)
            if (way) { if (k < 0) goto next; continue; }
            const float h = std::asin(std::min(1.f, s / 330));
            x = k * 165 * std::sin(h), z = -165 * std::cos(h);
          }
          men.push_back(Man(x - r.p[0], r.at[1], z - r.p[2]));
        }
        {
          std::vector<CamMan> one = {men[0], men[0]};       // (they start together, one walks off in 600 updates)
          MatchCam c;
          c.Start(one.data(), 2, r.turns, r.p[1], r.no == 126);
          for (int t = 0; t < 2400; ++t) {
            const float f = std::min(1.f, t / 600.f);
            float x = men[0].root[0] + (men[1].root[0] - men[0].root[0]) * f, z = men[0].root[2] + (men[1].root[2] - men[0].root[2]) * f;
            if (r.no == 120) {
              const float h = std::asin(std::min(1.f, s / 330)), g = -h + 2 * h * f;
              x = 165 * std::sin(g), z = -165 * std::cos(g);
            }
            one[1] = Man(x, r.at[1], z);
            c.Step(one.data(), 2);
          }
          float e[3], d[3];
          c.View(e, d);
          const float m[3] = {(one[0].root[0] + one[1].root[0]) / 2, 0, (one[0].root[2] + one[1].root[2]) / 2};
          const float dist = std::hypot(e[0] - m[0], e[2] - m[2]), hx = std::hypot(d[0], d[2]);
          float bx = 0, by = 0, nearest = 1e9;
          for (auto& q : one) {
            const float v[3] = {q.root[0] - e[0], q.root[1] - e[1], q.root[2] - e[2]};
            const float right = (v[0] * d[2] - v[2] * d[0]) / hx, w = v[0] * d[0] + v[1] * d[1] + v[2] * d[2];
            const float down = (v[1] - w * d[1]) / hx;
            bx = std::max(bx, std::fabs(right / w) / std::tan(0.2356f)), by = std::max(by, std::fabs(down / w) / 0.1495f);
            nearest = std::min(nearest, w);
          }
          std::printf("%d %-22s | %3.0f %-6s | d %4.0f nearest %4.0f eye %4.0f up, down %4.1f, x %.2f y %.2f | %4.0f\n", r.no, r.name, s,
                      way == 0 ? "beside" : way == 1 ? "behind" : "aslant", dist, nearest, -e[1], std::asin(d[1]) * 57.2958f, bx, by,
                      std::max(100.f, (s + 12) * 2.5f));
        }
      next:;
      }
}
