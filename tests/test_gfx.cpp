#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <set>
#include <vector>

#include "astro.h"
#include "gfx.h"

namespace {
constexpr Rgb kWhite = rgb(0xffffff);

struct Guarded {  // pixel memory between two guard bands
  static constexpr int kGuard = 4096;
  int w, h;
  std::vector<uint16_t> mem;
  Canvas c;
  explicit Guarded(int w_ = 480, int h_ = 480)
      : w(w_), h(h_), mem(size_t(w * h + 2 * kGuard), 0xBEEF), c(mem.data() + kGuard, w, h) {
    std::fill(mem.begin() + kGuard, mem.end() - kGuard, 0);
  }
  uint16_t at(int x, int y) const { return mem[size_t(kGuard + y * w + x)]; }
  double light(int x, int y) const { return from_565(at(x, y)).g / 255.0; }
  double sum() const {
    double s = 0;
    for (int y = 0; y < h; ++y)
      for (int x = 0; x < w; ++x) s += light(x, y);
    return s;
  }
  bool intact() const {
    return std::all_of(mem.begin(), mem.begin() + kGuard, [](uint16_t v) { return v == 0xBEEF; }) &&
           std::all_of(mem.end() - kGuard, mem.end(), [](uint16_t v) { return v == 0xBEEF; });
  }
};
}  // namespace

TEST_CASE("colors") {
  CHECK(to_565(rgb(0xff0000)) == 0xF800);
  CHECK(to_565(rgb(0x00ff00)) == 0x07E0);
  CHECK(to_565(kWhite) == 0xFFFF);
  CHECK(from_565(0xFFFF).b == 255);
  CHECK(mix(rgb(0x000000), rgb(0x6496c8), 0.5f).g == 75);
  CHECK(mix(rgb(0x102030), kWhite, 0).b == 0x30);
}

TEST_CASE("shapes outside the canvas do not touch other memory") {
  Guarded g;
  std::vector<uint16_t> pic(64 * 64, 0xFFFF);
  std::vector<uint8_t> a(64 * 64, 255);
  const Mask square(64, 64, a);
  std::vector<float> tops(480);
  for (float x : {-500.f, -20.f, 0.f, 240.f, 470.f, 980.f, 1e7f})
    for (float y : {-500.f, -20.f, 0.f, 240.f, 470.f, 980.f, -1e7f}) {
      g.c.circle(x, y, 40, kWhite);
      g.c.glow(x, y, 10, 60, kWhite, 200);
      g.c.moon(x, y, 36, 0.3, false, kWhite, 30);
      const Point p[] = {{x - 50, y - 40}, {x + 60, y}, {x, y + 70}};
      g.c.polygon(p, 3, kWhite);
      g.c.line({x - 30, y}, {x + 30, y + 50}, 7, kWhite);
      const int ix = int(std::clamp(x, -9999.f, 9999.f)), iy = int(std::clamp(y, -9999.f, 9999.f));
      g.c.sprite({pic.data(), a.data(), 64, 64}, ix, iy);
      g.c.mask(square, ix, iy, kWhite);
      std::fill(tops.begin(), tops.end(), y);
      g.c.fill_below(tops.data(), kWhite, kWhite, 0, 10);
      g.c.vertical_gradient(iy, iy + 100, {{0.f, kWhite}, {1.f, kWhite}});
    }
  CHECK(g.intact());
}

TEST_CASE("circle area and soft edge") {
  Guarded g(80, 80);
  g.c.circle(40.3f, 39.6f, 20, kWhite);
  CHECK(g.sum() == doctest::Approx(3.14159 * 400).epsilon(0.01));
  int soft = 0;
  for (int y = 0; y < 80; ++y)
    for (int x = 0; x < 80; ++x) soft += g.at(x, y) != 0 && g.at(x, y) != 0xFFFF;
  CHECK(soft >= 40);
}

TEST_CASE("polygon area") {
  Guarded g(80, 80);
  const Point tri[] = {{10.5f, 12.25f}, {66, 20}, {30, 70.5f}};
  g.c.polygon(tri, 3, kWhite);
  const double area = std::fabs((66 - 10.5) * (70.5 - 12.25) - (30 - 10.5) * (20 - 12.25)) / 2;
  CHECK(g.sum() == doctest::Approx(area).epsilon(0.01));
}

TEST_CASE("line is a capsule") {
  Guarded g(80, 80);
  g.c.line({20, 20}, {50, 60}, 6, kWhite);
  CHECK(g.sum() == doctest::Approx(50 * 6 + 3.14159 * 9).epsilon(0.02));
  CHECK(g.light(35, 40) == doctest::Approx(1));
}

TEST_CASE("half transparent circle") {
  Guarded g(80, 80);
  g.c.circle(40, 40, 20, kWhite, 128);
  CHECK(g.light(40, 40) == doctest::Approx(0.5).epsilon(0.04));
}

TEST_CASE("sky gradient has no wide bands") {
  Guarded g;
  g.c.vertical_gradient(0, 280, {{0.f, rgb(0x1f74d4)}, {1.f, rgb(0x62b4ee)}});
  int same = 0;
  for (int y = 1; y < 280; ++y) {
    bool equal = true;
    for (int x = 0; x < 480; ++x) equal &= g.at(x, y) == g.at(x, y - 1);
    same = equal ? same + 1 : 0;
    CHECK(same <= 2);
  }
  CHECK(std::abs(from_565(g.at(0, 0)).g - 0x74) <= 6);
  CHECK(std::abs(from_565(g.at(0, 279)).g - 0xb4) <= 6);
  CHECK(g.at(0, 281) == 0);
}

TEST_CASE("fill below follows the line of the hill") {
  Guarded g;
  std::vector<float> tops(480);
  for (int x = 0; x < 480; ++x) tops[size_t(x)] = 200 + x * 0.25f;
  g.c.fill_below(tops.data(), kWhite, kWhite, 200, 480);
  CHECK(g.at(100, 224) == 0);
  CHECK(g.at(100, 226) == 0xFFFF);
  CHECK(g.at(479, 479) == 0xFFFF);
  double area = 0;
  for (float t : tops) area += 480 - t;
  CHECK(g.sum() == doctest::Approx(area).epsilon(0.002));
}

TEST_CASE("glow fades to nothing") {
  Guarded g;
  g.c.glow(240, 240, 20, 120, kWhite, 200);
  CHECK(g.light(240, 240) == doctest::Approx(200 / 255.0).epsilon(0.06));
  CHECK(g.light(300, 240) < g.light(265, 240));
  CHECK(g.at(361, 240) == 0);
}

TEST_CASE("sprite transparency") {
  std::vector<uint16_t> pic(16, 0x1234);
  std::vector<uint8_t> a{0, 0, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255};
  Guarded g(8, 8);
  g.c.sprite({pic.data(), a.data(), 4, 4}, 2, 2, 0);
  CHECK(g.at(4, 2) == 0);
  g.c.sprite({pic.data(), a.data(), 4, 4}, 2, 2, 255);
  CHECK(g.at(2, 2) == 0);
  CHECK(g.at(4, 2) == 0x1234);
  CHECK(g.at(6, 2) == 0);
}

TEST_CASE("moon light matches the phase") {
  for (double p : {0.1, 0.25, 0.5, 0.75, 0.9}) {
    CAPTURE(p);
    Guarded g(100, 100);
    g.c.moon(50, 50, 40, p, false, kWhite, 0);
    CHECK(std::fabs(g.sum() / (3.14159 * 1600) - astro::moon_illumination(p)) < 0.03);
  }
}

TEST_CASE("moon side") {
  Guarded north(100, 100), south(100, 100), old_moon(100, 100);
  north.c.moon(50, 50, 40, 0.25, false, kWhite, 0);
  south.c.moon(50, 50, 40, 0.25, true, kWhite, 0);
  old_moon.c.moon(50, 50, 40, 0.75, false, kWhite, 0);
  CHECK(north.at(70, 50) == 0xFFFF);
  CHECK(north.at(30, 50) == 0);
  CHECK(south.at(70, 50) == 0);
  CHECK(south.at(30, 50) == 0xFFFF);
  CHECK(old_moon.at(30, 50) == 0xFFFF);
}

TEST_CASE("skyline protects the land") {
  std::vector<int16_t> sky(480, 250);
  std::vector<uint8_t> a(64 * 64, 255);
  std::vector<uint16_t> pic(64 * 64, 0xFFFF);
  Guarded g;
  g.c.clip_skyline(sky.data(), 250);
  g.c.circle(240, 250, 40, kWhite);
  g.c.line({100, 200}, {100, 300}, 5, kWhite);
  g.c.mask(Mask(64, 64, a), 300, 220, kWhite);
  g.c.sprite({pic.data(), a.data(), 64, 64}, 400, 220);
  g.c.moon(50, 250, 36, 0.5, false, kWhite, 0);
  g.c.glow(240, 250, 20, 90, kWhite, 200);
  const Point p[] = {{150, 200}, {200, 200}, {175, 300}};
  g.c.polygon(p, 3, kWhite);
  for (int x = 0; x < 480; ++x)
    for (int y = 250; y < 300; ++y) REQUIRE(g.at(x, y) == 0);
  CHECK(g.at(240, 249) == 0xFFFF);
  g.c.clip_skyline(nullptr, 0);
  g.c.circle(240, 250, 40, kWhite);
  CHECK(g.at(240, 260) == 0xFFFF);
}

TEST_CASE("vertical tint follows its strength") {
  Guarded g;
  g.c.vertical_tint(100, 201, kWhite, {{0.f, 0.f}, {0.5f, 0.6f}, {1.f, 0.f}});
  double mid = 0;
  for (int x = 0; x < 480; ++x) mid += g.light(x, 150) / 480;
  CHECK(mid == doctest::Approx(0.6).epsilon(0.05));
  CHECK(g.at(10, 99) == 0);
  CHECK(g.at(10, 202) == 0);
}

TEST_CASE("blending does not add a color tint") {
  const Rgb below = from_565(to_565(rgb(0x5cb2f0))), above = from_565(to_565(rgb(0xf7fafc)));
  double red = 0;
  int n = 0;
  for (int a = 8; a < 255; a += 8, ++n) {
    Guarded g(8, 8);
    std::vector<uint16_t> pic(64, to_565(below));
    const std::vector<uint8_t> solid(64, 255), part(64, uint8_t(a));
    g.c.sprite({pic.data(), solid.data(), 8, 8}, 0, 0);
    g.c.mask(Mask(8, 8, part), 0, 0, above);
    red += from_565(g.at(4, 4)).r - (below.r + (above.r - below.r) * ((a * 33) >> 8) / 32.0);
  }
  CHECK(std::fabs(red / n) < 1.5);
}

TEST_CASE("mask draws empty, soft and solid parts") {
  std::vector<uint8_t> a;
  for (int i = 0; i < 64; ++i) a.push_back(uint8_t(i % 8 < 2 ? 0 : i % 8 < 4 ? 128 : 255));
  Guarded g(12, 12);
  g.c.mask(Mask(8, 8, a), 2, 2, kWhite);
  CHECK(g.at(3, 5) == 0);
  CHECK(g.light(4, 5) == doctest::Approx(0.5).epsilon(0.05));
  CHECK(g.at(7, 5) == 0xFFFF);
  CHECK(g.at(9, 5) == 0xFFFF);
  CHECK(g.at(10, 5) == 0);
  Guarded cut(6, 6);
  cut.c.mask(Mask(8, 8, a), -5, -3, kWhite, 128);
  CHECK(cut.light(1, 1) == doctest::Approx(0.5).epsilon(0.05));
  CHECK(cut.at(3, 1) == 0);
}

TEST_CASE("small circles and thin lines keep their weight") {
  for (float r : {0.7f, 1.3f, 2.2f, 5.f}) {
    CAPTURE(r);
    Guarded g(40, 40);
    g.c.circle(20.3f, 19.8f, r, kWhite);
    CHECK(g.sum() == doctest::Approx(3.14159 * r * r).epsilon(r < 1 ? 0.35 : 0.12));
  }
}

TEST_CASE("a band covers whole rows and looks like the same polygon") {
  std::vector<uint16_t> a(480 * 60, to_565(rgb(0x204060))), b = a;
  // The canvas starts at row 100, as a strip of the picture does.
  Canvas(a.data(), 480, 60, 100).band(120, 480, rgb(0xffffff), 50);
  const Point box[] = {{0, 120}, {480, 120}, {480, 480}, {0, 480}};
  Canvas(b.data(), 480, 60, 100).polygon(box, 4, rgb(0xffffff), 50);
  CHECK(a == b);
  CHECK(a[19 * 480] == to_565(rgb(0x204060)));
  CHECK(a[20 * 480] != to_565(rgb(0x204060)));
}
