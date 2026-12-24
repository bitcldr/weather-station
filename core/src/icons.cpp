#include "icons.h"

#include <cmath>

void draw_icon(Canvas& c, Weather w, bool day, double moon_phase, bool southern, float cx, float cy,
               float s) {
  constexpr Rgb kWhite = rgb(0xffffff), kSun = rgb(0xffc53d), kDrop = rgb(0x8fd3ff);
  const auto at = [&](float x, float y) { return Point{cx + x * s, cy + y * s}; };

  if (w == Weather::Clear) {
    if (!day) {
      c.moon(cx, cy, 14 * s, moon_phase, southern, rgb(0xffe7a3), 46);
      return;
    }
    c.circle(cx, cy, 11 * s, kSun);
    for (int i = 0; i < 8; ++i) {
      const float a = i * 0.7853982f, x = std::cos(a), y = std::sin(a);
      c.line(at(x * 15, y * 15), at(x * 19, y * 19), 3 * s, kSun);
    }
    return;
  }
  if (w == Weather::Fog) {
    c.line(at(-14, -8), at(10, -8), 4 * s, kWhite);
    c.line(at(-18, 0), at(16, 0), 4 * s, kWhite);
    c.line(at(-10, 8), at(18, 8), 4 * s, kWhite);
    return;
  }
  const Rgb cloud = w == Weather::Storm ? rgb(0xc3cbe0) : kWhite;
  c.line(at(-11.9f, 0.2f), at(11.9f, 0.2f), 9.7f * s, cloud);
  const struct { float x, y, r; } puffs[] = {{-7.6f, -5.2f, 6.5f}, {1.6f, -8.4f, 8.6f}, {10.3f, -3.5f, 5.4f}};
  for (const auto& p : puffs) c.circle(cx + p.x * s, cy + p.y * s, p.r * s, cloud);

  const float drops[] = {-8, 1, 10};
  if (w == Weather::Rain)
    for (float x : drops) c.line(at(x, 10), at(x - 3, 17), 3 * s, kDrop);
  if (w == Weather::Snow)
    for (int i = 0; i < 3; ++i) c.circle(cx + drops[i] * s, cy + (i == 1 ? 17 : 12) * s, 2.4f * s, kWhite);
  if (w == Weather::Storm) {
    const Point bolt[] = {at(3, 6), at(-6, 15), at(0, 15), at(-3, 23), at(8, 12), at(2, 12)};
    c.polygon(bolt, 6, kSun);
  }
}
