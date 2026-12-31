// WWE SmackDown vs. Raw 2011 - sin, cos, tan, asin, atan, atan2 and hypot with the same bits on every PC, phone and console: only +, -, *, /,
// sqrt and floor on doubles, which IEEE 754 fixes to the last bit, then one rounding to float. The C library's own differ from one system to
// the next. For everything in the backstage rooms that a match reads (online both sides must get the same); pictures and logs may use either.
// To be built with -ffp-contract=off (CMakeLists.txt), or a phone joins a * b + c into one step and rounds otherwise.
// The series are fdlibm's (k_sin.c, k_cos.c) and atan's is a plain odd one after two halvings; no game parts in here.
#pragma once

#include <cmath>

namespace svr2011::same {

inline double SinPart(double x) {  // (|x| <= pi / 4)
  const double z = x * x;
  return x + x * z * (-1.66666666666666324348e-01 + z * (8.33333333332248946124e-03 + z * (-1.98412698298579493134e-04 +
         z * (2.75573137070700676789e-06 + z * (-2.50507602534068634195e-08 + z * 1.58969099521155010221e-10)))));
}
inline double CosPart(double x) {
  const double z = x * x;
  return 1.0 - 0.5 * z + z * z * (4.16666666666666019037e-02 + z * (-1.38888888888741095749e-03 + z * (2.48015872894767294178e-05 +
         z * (-2.75573143513906633035e-07 + z * (2.08757232129817482790e-09 + z * -1.13596475577881948265e-11)))));
}
// quarter turns away from 0, and what is left (x: a float's value; the rooms' angles are small: exact enough to 1e5)
inline int Quarter(double x, double* left) {
  const double n = std::floor(x * 0.63661977236758134308 + 0.5);
  *left = (x - n * 1.57079632673412561417e+00) - n * 6.07710050650619224932e-11;
  return int((long long)(n) & 3);
}
inline double SinD(double x) {
  double r;
  const int q = Quarter(x, &r);
  const double v = q & 1 ? CosPart(r) : SinPart(r);
  return q & 2 ? -v : v;
}
inline double CosD(double x) {
  double r;
  const int q = Quarter(x, &r);
  const double v = q & 1 ? SinPart(r) : CosPart(r);
  return q == 1 || q == 2 ? -v : v;
}
inline double AtanD(double x) {
  const bool neg = x < 0;
  if (neg) x = -x;
  const bool turned = x > 1;
  if (turned) x = 1 / x;
  double by = 1;  // (halved until small: atan x = 2 atan(x / (1 + sqrt(1 + x x))))
  for (int i = 0; i < 2; ++i) x = x / (1 + std::sqrt(1 + x * x)), by *= 2;
  const double z = x * x;
  double s = 0;
  for (int k = 23; k >= 1; k -= 2) s = 1.0 / k - z * s;
  double v = by * x * s;
  if (turned) v = 1.57079632679489661923 - v;
  return neg ? -v : v;
}
inline double Atan2D(double y, double x) {
  if (x > 0) return AtanD(y / x);
  if (x < 0) return y < 0 || (y == 0 && std::signbit(y)) ? AtanD(y / x) - 3.14159265358979323846 : AtanD(y / x) + 3.14159265358979323846;
  return y > 0 ? 1.57079632679489661923 : y < 0 ? -1.57079632679489661923 : std::signbit(x) ? (std::signbit(y) ? -3.14159265358979323846 : 3.14159265358979323846) : y;
}

inline float sin(float x) { return float(SinD(x)); }
inline float cos(float x) { return float(CosD(x)); }
inline float tan(float x) { return float(SinD(x) / CosD(x)); }
inline float atan(float x) { return float(AtanD(x)); }
inline float atan2(float y, float x) { return float(Atan2D(y, x)); }
inline float asin(float x) { return float(Atan2D(x, std::sqrt((1.0 - double(x)) * (1.0 + double(x))))); }
inline float hypot(float x, float y) { return float(std::sqrt(double(x) * x + double(y) * y)); }
inline float hypot(float x, float y, float z) { return float(std::sqrt(double(x) * x + double(y) * y + double(z) * z)); }

}  // namespace svr2011::same
