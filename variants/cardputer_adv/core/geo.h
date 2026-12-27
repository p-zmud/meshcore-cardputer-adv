#pragma once
#include <math.h>
#include <stdint.h>
#include <stdio.h>

namespace geo {
inline double rad(double d) { return d * 0.017453292519943295; }
inline double km(double la1, double lo1, double la2, double lo2) {
  double a = sin(rad(la2 - la1) / 2), b = sin(rad(lo2 - lo1) / 2);
  return 12742 * asin(sqrt(fmin(1, a * a + cos(rad(la1)) * cos(rad(la2)) * b * b)));
}
inline double bearing(double la1, double lo1, double la2, double lo2) {
  double y = sin(rad(lo2 - lo1)) * cos(rad(la2));
  double x = cos(rad(la1)) * sin(rad(la2)) - sin(rad(la1)) * cos(rad(la2)) * cos(rad(lo2 - lo1));
  double d = atan2(y, x) / 0.017453292519943295;
  return d < 0 ? d + 360 : d;
}
inline const char *compass(double d) {
  static const char *N[] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
  return N[(int)((d + 22.5) / 45) & 7];
}
inline void distance(char *b, size_t n, double k) {
  if (k < 1) snprintf(b, n, "%d m", (int)(k * 1000 + 0.5));
  else snprintf(b, n, k < 10 ? "%.1f km" : "%.0f km", k);
}
inline bool valid(double la, double lo) { return (la != 0 || lo != 0) && fabs(la) <= 90 && fabs(lo) <= 180; }
} // namespace geo
