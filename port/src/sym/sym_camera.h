// SYM's two match cameras (port/docs/sym_modding/50_camera.md), as its program moves them update by update: no game code in
// here, so that it can be run on its own (port/tools/sym/re/tools/sym_camera_sim.cpp).
// Places are a SYM room's: y down, turned half round from ours; the caller turns them (hctp/camera.cpp).
#pragma once

namespace svr2011::sym {

struct CamMan {
  float root[3] = {};                              // his hips
  float head[3] = {}, toe[2][3] = {};              // (only the camera that keeps its heading asks for these)
};

class MatchCam {
 public:
  // A room comes up. turning: CCamGame20, places counted from its turning point (x, z; height 'point_y'); else CCamGame3,
  // places counted from the room's zero point. slow_start: the Parking (SYM's own test for stage 26)
  void Start(const CamMan* men, int n, bool turning, float point_y, bool slow_start);
  void Step(const CamMan* men, int n);             // one update
  // What it shows: the eye and the way through the middle of the picture (length 1)
  void View(float eye[3], float dir[3]) const;

  bool turning = false;
  float heading = 0, pitch = 0, distance = 0;      // (turning: radians, from the axis' point to the eye)
  float size = 0;                                  // (turning: the men's circle in the picture, SYM holds it at 235 to 240)

 private:
  void Turn(const CamMan* men, int n);
  void Hold(const CamMan* men, int n);
  bool slow_ = false;
  int count_ = 0;
  float point_y_ = 0, far_ = 0;
  float at_[3] = {}, to_[3] = {}, look_[3] = {};   // (heading kept: the eye, where it goes, the way it looks)
};

// SYM's fixed cameras (CFixCamera 0x1729b0, text 50005): the eye stands in one place, looks straight at the men of a big move and
// zooms until they have their size. Turned places and ours give the same picture: only what is seen from the eye counts.
class FixCam {
 public:
  static constexpr float kZoom = 665.6f;           // (its lens as a shot starts; the match cameras' is 1536)
  void Start(const float eye[3], const float at[3]);
  // one update; hips: the men's, the one who does the move first. 'zoom' is one number for all of SYM's fixed cameras
  void Step(const float (*hips)[3], int n, float* zoom);
  // the eye, the way through the middle of the picture (length 1) and how much closer than 2011's lens of the moment it
  // shows. lens: that one, half its picture's height at a distance of 1 (the match's is 17 degrees high, a move's own camera has another)
  void View(float zoom, float eye[3], float dir[3], float* closer, float lens = 0.1494510f) const;
  float size = 0, away = 0;                        // (the men's circle in the picture, held at 230 to 245; how far off they are)

 private:
  float eye_[3] = {}, look_[3] = {};
};

}  // namespace svr2011::sym
