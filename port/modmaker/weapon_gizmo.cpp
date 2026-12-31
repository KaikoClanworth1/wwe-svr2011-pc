// The weapon's handles (weapon_gizmo.h). They stand in the palm and lie along the axes a WeaponHold's move is measured on, so an
// arrow changes one of its three numbers and no other.
#include "weapon_gizmo.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "app.h"
#include "char_preview.h"
#include "imgui.h"

namespace mm {
namespace weapon_gizmo {

namespace {

constexpr float kPi = 3.14159265f, kDeg = 180 / kPi;
constexpr int kSteps = 64;  // (of a ring)
constexpr ImU32 kColour[3] = {IM_COL32(240, 75, 75, 255), IM_COL32(80, 220, 100, 255), IM_COL32(90, 150, 255, 255)};

struct V3 {
  float x = 0, y = 0, z = 0;
};
V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 Of(const float* v) { return {v[0], v[1], v[2]}; }
float Dot(ImVec2 a, ImVec2 b) { return a.x * b.x + a.y * b.y; }
ImVec2 Less(ImVec2 a, ImVec2 b) { return ImVec2(a.x - b.x, a.y - b.y); }
float Long(ImVec2 a) { return std::sqrt(Dot(a, a)); }

// The view this frame: the palm, the hand's axes and how a place gets on the screen.
struct View {
  char_preview::WeaponEye e;
  ImVec2 at, size;
  V3 palm, axis[3];  // (the world's)
  float unit = 0;    // (a pixel at the palm, in game units)
  bool Screen(V3 p, ImVec2& out) const {
    const V3 d = p - Of(e.eye);
    const float z = Dot(d, Of(e.fwd));
    if (z < 0.05f) return false;
    out = ImVec2(at.x + (Dot(d, Of(e.right)) / (z * e.half * size.x / size.y) + 1) / 2 * size.x, at.y + (1 - Dot(d, Of(e.up)) / (z * e.half)) / 2 * size.y);
    return true;
  }
  // The ring round axis a: its place at `angle`, from the palm.
  V3 Round(int a, float angle) const { return axis[(a + 1) % 3] * std::cos(angle) + axis[(a + 2) % 3] * std::sin(angle); }
};

struct Mouse {
  ImVec2 at;
  bool over = false, down = false, fine = false, whole = false;
};

// What is held: which (0 to 2 an arrow, 3 to 5 a ring, -1 none), how far it is pulled for one unit (game units, radians), how far it is by now and
// where the weapon was.
struct Drag {
  int handle = -1;
  ImVec2 along, last;
  float sum = 0, put = 0;  // (put: in cm or degrees, as the weapon shows it)
  char_preview::WeaponFit from;
} g_drag;
int g_over = -1, g_last = -10;
bool g_was_down = false;

float ArrowLong() { return 95 * g_scale; }
float RingLong() { return 62 * g_scale; }

bool Look(View& v) {
  if (!char_preview::GetWeaponEye(v.e)) return false;
  v.at = ImGui::GetItemRectMin(), v.size = ImGui::GetItemRectSize();
  if (v.size.x < 32 || v.size.y < 32) return false;
  v.palm = Of(v.e.palm);
  for (int a = 0; a < 3; ++a) v.axis[a] = {v.e.r[a], v.e.r[3 + a], v.e.r[6 + a]};
  const float far_off = Dot(v.palm - Of(v.e.eye), Of(v.e.fwd));
  if (far_off < 0.05f) return false;
  v.unit = far_off * v.e.half * 2 / v.size.y;
  return true;
}

// An arrow's two ends. False: it points at the eye, nothing to pull.
bool Arrow(const View& v, int a, ImVec2& from, ImVec2& to) {
  return v.Screen(v.palm, from) && v.Screen(v.palm + v.axis[a] * (ArrowLong() * v.unit), to) && Long(Less(to, from)) > 14 * g_scale;
}
// The half of a ring that is turned to the eye (all of it when it is seen flat).
bool Near(const View& v, int a, float angle) {
  const V3 look = Of(v.e.fwd);
  return std::fabs(Dot(v.axis[a], look)) > 0.93f || Dot(v.Round(a, angle), look) < 0.05f;
}

// The handle under the mouse, and on a ring where.
int Find(const View& v, ImVec2 m, float& angle) {
  int best = -1;
  float least = 9 * g_scale;
  ImVec2 from, to;
  for (int a = 0; a < 3; ++a) {
    if (!Arrow(v, a, from, to)) continue;
    const ImVec2 d = Less(to, from);
    const float t = std::clamp(Dot(Less(m, from), d) / Dot(d, d), 0.3f, 1.0f);  // (not at the palm: there all three meet)
    const float off = Long(Less(m, ImVec2(from.x + d.x * t, from.y + d.y * t))) - (t > 0.85f ? 3 * g_scale : 0);  // (its head is thicker)
    if (off < least) least = off, best = a;
  }
  for (int a = 0; a < 3; ++a)
    for (int k = 0; k < kSteps * 2; ++k) {
      const float at = float(k) * kPi / kSteps;
      ImVec2 p;
      if (!Near(v, a, at) || !v.Screen(v.palm + v.Round(a, at) * (RingLong() * v.unit), p)) continue;
      if (const float off = Long(Less(m, p)); off < least - 0.01f) least = off, best = 3 + a, angle = at;
    }
  return best;
}

// How the mouse goes for one unit of the handle: a game unit along an arrow, a radian of a ring from `angle` on.
bool Along(const View& v, int handle, float angle, ImVec2& out) {
  ImVec2 p, q;
  if (handle < 3) {
    if (!Arrow(v, handle, p, q)) return false;
    out = Less(q, p);
    const float k = 1 / (ArrowLong() * v.unit);
    out.x *= k, out.y *= k;
    return true;
  }
  const int a = handle - 3;
  const float r = RingLong() * v.unit, step = 0.05f;
  if (!v.Screen(v.palm + v.Round(a, angle - step) * r, p) || !v.Screen(v.palm + v.Round(a, angle + step) * r, q)) return false;
  out = Less(q, p);
  out.x /= 2 * step, out.y /= 2 * step;
  const float l = Long(out), least = RingLong() * 0.5f;
  if (l < 1e-3f) return false;
  if (l < least) out.x *= least / l, out.y *= least / l;  // (where the ring runs to the eye a pixel would be too much)
  return true;
}

// The drag so far, in cm or degrees; whole: to the next cm, the next 5 degrees.
float Amount(bool whole) {
  const bool ring = g_drag.handle >= 3;
  const float n = g_drag.sum * (ring ? kDeg : 10.0f), step = ring ? 5.0f : 1.0f;
  return whole ? std::round(n / step) * step : n;
}

// The weapon as it was, moved or turned by `amount`, in the hand's own frame.
void Put(const View& v, float amount) {
  char_preview::WeaponFit f = g_drag.from;
  if (g_drag.handle < 3) {
    f.t[g_drag.handle] += amount / 10;
  } else {
    const int a = g_drag.handle - 3, b = (a + 1) % 3, c = (a + 2) % 3;
    const float co = std::cos(amount / kDeg), si = std::sin(amount / kDeg);
    const V3 d = v.palm - Of(v.e.t);
    const float palm[3] = {Dot(v.axis[0], d), Dot(v.axis[1], d), Dot(v.axis[2], d)};
    auto turn = [&](float& y, float& z) {
      const float was = y;
      y = co * was - si * z, z = si * was + co * z;
    };
    for (int k = 0; k < 3; ++k) turn(f.r[b * 3 + k], f.r[c * 3 + k]);
    f.t[b] -= palm[b], f.t[c] -= palm[c];
    turn(f.t[b], f.t[c]);
    f.t[b] += palm[b], f.t[c] += palm[c];
  }
  char_preview::SetWeaponFit(f);
  g_drag.put = amount;
}

// One frame of the mouse. True: a handle was let go and the weapon isn't where it was.
bool Step(const View& v, const Mouse& m) {
  const bool pressed = m.down && !g_was_down;
  g_was_down = m.down;
  if (g_drag.handle >= 0) {
    if (m.down) {
      const float n = Dot(Less(m.at, g_drag.last), g_drag.along) / Dot(g_drag.along, g_drag.along);
      g_drag.last = m.at, g_drag.sum += n * (m.fine ? 0.2f : 1.0f);
      Put(v, Amount(m.whole));
      return false;
    }
    const bool changed = g_drag.put != 0;
    g_drag.handle = -1;
    return changed;
  }
  float angle = 0;
  g_over = m.over ? Find(v, m.at, angle) : -1;
  if (!pressed || g_over < 0 || !Along(v, g_over, angle, g_drag.along)) return false;
  g_drag.handle = g_over, g_drag.last = m.at, g_drag.sum = 0, g_drag.put = 0;
  g_drag.from = char_preview::GetWeaponFit();
  char_preview::Play().playing = false;  // (it stands still to be worked on)
  return false;
}

void Paint(const View& v) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->PushClipRect(v.at, ImVec2(v.at.x + v.size.x, v.at.y + v.size.y), true);
  const int lit = g_drag.handle >= 0 ? g_drag.handle : g_over;
  auto colour = [&](int handle, int alpha) {
    const ImU32 c = handle == lit ? IM_COL32(255, 225, 70, 255) : kColour[handle % 3];
    if (g_drag.handle >= 0 && handle != lit) alpha = alpha * 2 / 5;
    return (c & ~IM_COL32_A_MASK) | ImU32(alpha) << IM_COL32_A_SHIFT;
  };
  for (int a = 0; a < 3; ++a) {
    ImVec2 last;
    bool have = false;
    for (int k = 0; k <= kSteps; ++k) {
      const float at = float(k) * 2 * kPi / kSteps;
      ImVec2 p;
      const bool ok = v.Screen(v.palm + v.Round(a, at) * (RingLong() * v.unit), p);
      if (ok && have) {
        const bool near_half = Near(v, a, at - kPi / kSteps);
        dl->AddLine(last, p, colour(3 + a, near_half ? 235 : 60), (near_half ? 2.5f : 1.5f) * g_scale);
      }
      last = p, have = ok;
    }
  }
  for (int a = 0; a < 3; ++a) {
    ImVec2 from, to;
    if (!Arrow(v, a, from, to)) continue;
    const ImVec2 d = Less(to, from);
    const float l = Long(d), head = 12 * g_scale;
    const ImVec2 u(d.x / l, d.y / l), neck(to.x - u.x * head, to.y - u.y * head);
    dl->AddLine(from, neck, colour(a, 235), 3 * g_scale);
    dl->AddTriangleFilled(to, ImVec2(neck.x - u.y * head * 0.5f, neck.y + u.x * head * 0.5f), ImVec2(neck.x + u.y * head * 0.5f, neck.y - u.x * head * 0.5f), colour(a, 255));
  }
  ImVec2 mid;
  if (g_drag.handle >= 0 && v.Screen(v.palm, mid)) {  // (how far by now)
    char say[48];
    if (g_drag.handle < 3) std::snprintf(say, sizeof say, "%+.1f cm", double(g_drag.put));
    else std::snprintf(say, sizeof say, "%+.0f degrees", double(g_drag.put));
    const ImVec2 s = ImGui::CalcTextSize(say), p(mid.x - s.x / 2, mid.y + ArrowLong() + 6 * g_scale);
    dl->AddRectFilled(ImVec2(p.x - 6, p.y - 3), ImVec2(p.x + s.x + 6, p.y + s.y + 3), IM_COL32(20, 22, 26, 210), 4);
    dl->AddText(p, IM_COL32(255, 235, 150, 255), say);
  }
  dl->PopClipRect();
}

// ---- the test's mouse: on the handle, down, twenty frames of pulling, up (or not)
struct Test {
  int handle = -1, frame = -30;  // (a moment for the pose to stand)
  float amount = 0;
  bool hold = false, begun = false;
  ImVec2 at, along;
};
Test& TheTest() {
  static Test t = [] {
    Test n;
    int hold = 0;
    if (const char* s = std::getenv("SVR2011_MM_WEAPON_HANDLE"); s && std::sscanf(s, "%d,%f,%d", &n.handle, &n.amount, &hold) >= 2) n.hold = hold != 0;
    else n.handle = -1;
    if (n.handle > 5) n.handle = -1;
    return n;
  }();
  return t;
}
bool TestMouse(const View& v, Mouse& m) {
  Test& t = TheTest();
  if (t.handle < 0) return false;
  if (++t.frame < 0) return false;
  if (!t.begun) {
    t.begun = true;
    bool found = false;
    if (t.handle < 3) {
      ImVec2 from, to;
      found = Arrow(v, t.handle, from, to) && Along(v, t.handle, 0, t.along);
      t.at = ImVec2(from.x + (to.x - from.x) * 0.95f, from.y + (to.y - from.y) * 0.95f);
    }
    for (int k = 0; t.handle >= 3 && k < kSteps * 2 && !found; ++k) {  // (a spot of the ring where no other handle is nearer)
      const float at = float(k) * kPi / kSteps;
      float angle = 0;
      ImVec2 p;
      if (Near(v, t.handle - 3, at) && v.Screen(v.palm + v.Round(t.handle - 3, at) * (RingLong() * v.unit), p) && Find(v, p, angle) == t.handle)
        t.at = p, found = Along(v, t.handle, angle, t.along);
    }
    if (!found) {
      Log("weapon handles: test handle " + std::to_string(t.handle) + " can't be taken from here");
      t.handle = -1;
      return false;
    }
  }
  const float pulled = std::clamp(float(t.frame - 2) / 20, 0.0f, 1.0f) * t.amount / (t.handle < 3 ? 10.0f : kDeg);
  m = {};
  m.at = ImVec2(t.at.x + t.along.x * pulled, t.at.y + t.along.y * pulled);
  m.over = true, m.down = t.frame >= 1 && (t.hold || t.frame < 25);
  if (t.frame == 24) {
    const auto& f = char_preview::GetWeaponFit();
    char say[240];
    std::snprintf(say, sizeof say, "weapon handles: test handle %d (held: %d), wanted %.1f, is %.1f; moved %.2f %.2f %.2f cm, turned to %.3f %.3f %.3f / %.3f %.3f %.3f / %.3f %.3f %.3f",
                  t.handle, g_drag.handle, double(t.amount), double(g_drag.put), double(f.t[0] * 10), double(f.t[1] * 10), double(f.t[2] * 10), double(f.r[0]), double(f.r[1]),
                  double(f.r[2]), double(f.r[3]), double(f.r[4]), double(f.r[5]), double(f.r[6]), double(f.r[7]), double(f.r[8]));
    Log(say);
  }
  if (!t.hold && t.frame > 26) t.handle = -1;
  return true;
}

}  // namespace

bool Dragging() { return g_drag.handle >= 0; }

bool Draw(bool shown) {
  const int frame = ImGui::GetFrameCount();
  if (frame > g_last + 1) g_drag.handle = -1, g_over = -1, g_was_down = true;  // (the page was left: a button held since then takes nothing)
  g_last = frame;
  View v;
  if (!Look(v)) {  // (gone while held: what was done by then counts)
    const bool changed = g_drag.handle >= 0 && g_drag.put != 0;
    g_drag.handle = -1, g_over = -1;
    return changed;
  }
  const ImGuiIO& io = ImGui::GetIO();
  Mouse m{io.MousePos, shown && ImGui::IsItemHovered() && !char_preview::WeaponDragging(), ImGui::IsMouseDown(ImGuiMouseButton_Left), io.KeyShift, io.KeyCtrl};
  if (shown) TestMouse(v, m);
  const bool done = Step(v, m);
  if (g_over >= 0 || g_drag.handle >= 0) char_preview::KeepMouse();
  if (shown || g_drag.handle >= 0) Paint(v);
  return done;
}

}  // namespace weapon_gizmo
}  // namespace mm
