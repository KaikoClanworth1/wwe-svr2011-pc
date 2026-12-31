// SYM's fixed cameras (src/sym/sym_camera.cpp FixCam) on two men standing still: reads 'fixcam' lines, prints for each eye what it shows
// after 1, 60 and 600 updates: eye, way, how high the picture is (degrees). clang++ -O2 -std=c++20 -I port/src fix_camera_sim.cpp port/src/sym/sym_camera.cpp
#include <cmath>
#include <cstdio>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "sym/sym_camera.h"
using svr2011::sym::FixCam;
int main() {
  std::string line, word;
  for (int no = 0; std::getline(std::cin, line);) {
    std::istringstream in(line);
    if (!(in >> word) || word != "fixcam") continue;
    std::vector<float> v;
    for (float q; in >> q;) v.push_back(q);
    for (size_t e = 4; e + 2 < v.size(); e += 3) {
      const float men[2][3] = {{v[0] - 4, v[1] - 10, v[2]}, {v[0] + 4, v[1] - 10, v[2]}};
      FixCam c;
      c.Start(&v[e], &v[0]);
      float zoom = FixCam::kZoom, eye[3], dir[3], closer;
      for (int u = 1; u <= 600; ++u) {
        c.Step(men, 2, &zoom);
        if (u != 1 && u != 60 && u != 600) continue;
        c.View(zoom, eye, dir, &closer);
        std::printf("%d %zu %d  %.2f %.2f %.2f  %.4f %.4f %.4f  %.2f  size %.0f zoom %.0f closer %.2f away %.0f\n", no, (e - 4) / 3, u, eye[0], eye[1], eye[2],
                    dir[0], dir[1], dir[2], 2 * std::atan(std::tan(0.14835299f) / closer) * 57.29578f, c.size, zoom, closer, c.away);
      }
    }
    ++no;
  }
}
