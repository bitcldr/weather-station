#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "golden.h"
#include "icons.h"
#include "scene.h"

namespace {

astro::SkyState sky(bool day, float arc) {
  const float s = std::sin(3.14159f * arc);
  return {day ? s : -s, arc, day};
}

const Hill& sample_hill() {
  static const Hill hill = [] {
    Forecast f{};
    const float t[] = {21, 22, 23, 24.2f, 25, 25.6f, 26, 25.8f, 25, 24, 23, 22, 21, 20, 19};
    f.hour_count = 15;
    for (int i = 0; i < 15; ++i) f.hours[size_t(i)] = {i * 3600LL, t[i], 0, 0, Weather::Clear};
    return Hill::build(&f, 2 * 3600);
  }();
  return hill;
}

SceneInput input(Weather w, bool day, float arc, double phase = 0.4, uint32_t ms = 20000) {
  return {sky(day, arc), phase, false, w, w, 1.f, ms, &sample_hill()};
}

std::vector<uint16_t> draw_with(Scene& s, const SceneInput& in) {
  std::vector<uint16_t> px(480 * 480, 0x1234);
  s.prepare(in);
  s.draw(px.data(), 0, 480);
  return px;
}

std::vector<uint16_t> draw(const SceneInput& in) {
  Scene s;
  return draw_with(s, in);
}

int count_near(const std::vector<uint16_t>& px, Rgb want, int tolerance) {
  int n = 0;
  for (uint16_t v : px) {
    const Rgb c = from_565(v);
    n += std::abs(c.r - want.r) <= tolerance && std::abs(c.g - want.g) <= tolerance &&
         std::abs(c.b - want.b) <= tolerance;
  }
  return n;
}

double brightness(const std::vector<uint16_t>& px) {
  double s = 0;
  for (uint16_t v : px) s += from_565(v).g;
  return s / double(px.size());
}

bool same(Rgb a, Rgb b) { return a.r == b.r && a.g == b.g && a.b == b.b; }

}  // namespace

TEST_CASE("palette keys") {
  CHECK(same(scene_palette(0.5f, Weather::Clear).sky_top, rgb(0x1f74d4)));
  CHECK(same(scene_palette(0.5f, Weather::Clear).sky_low, rgb(0xcfeef2)));
  CHECK(same(scene_palette(-0.4f, Weather::Clear).sky_top, rgb(0x0a1038)));
  CHECK(same(scene_palette(-1.f, Weather::Clear).hill[3], rgb(0x11163a)));
  CHECK(scene_palette(-0.4f, Weather::Clear).night == 1);
  CHECK(scene_palette(0.5f, Weather::Clear).night == 0);
}

TEST_CASE("palette changes without jumps") {
  for (int w = 0; w < kWeatherCount; ++w) {
    ScenePalette a = scene_palette(-1, Weather(w));
    for (int i = -99; i <= 100; ++i) {
      ScenePalette b = scene_palette(float(i) / 100, Weather(w));
      const std::pair<Rgb, Rgb> pairs[] = {{a.sky_top, b.sky_top}, {a.sky_mid, b.sky_mid},
                                           {a.sky_low, b.sky_low}, {a.hill[0], b.hill[0]},
                                           {a.hill[1], b.hill[1]}, {a.hill[2], b.hill[2]},
                                           {a.hill[3], b.hill[3]}};
      for (auto [p, q] : pairs) {
        CHECK(std::abs(p.r - q.r) <= 12);
        CHECK(std::abs(p.g - q.g) <= 12);
        CHECK(std::abs(p.b - q.b) <= 12);
      }
      a = b;
    }
  }
}

TEST_CASE("the sun shows in clear weather and hides in rain") {
  CHECK(count_near(draw(input(Weather::Clear, true, 0.5f)), rgb(0xffd34d), 20) > 2500);
  CHECK(count_near(draw(input(Weather::Rain, true, 0.5f)), rgb(0xffd34d), 20) == 0);
  CHECK(count_near(draw(input(Weather::Storm, true, 0.5f)), rgb(0xffd34d), 20) == 0);
}

TEST_CASE("an overcast sky hides the sun, the moon and the stars") {
  CHECK(count_near(draw(input(Weather::Cloudy, true, 0.5f)), rgb(0xffd34d), 40) > 1000);
  CHECK(count_near(draw(input(Weather::Overcast, true, 0.5f)), rgb(0xffd34d), 40) == 0);
  // Without a moon and stars, the phase and the twinkling change nothing.
  CHECK(draw(input(Weather::Overcast, false, 0.5f, 0.5)) == draw(input(Weather::Overcast, false, 0.5f, 0.05)));
  CHECK(count_near(draw(input(Weather::Overcast, false, 0.5f, 0.5)), rgb(0xfff3cf), 40) <
        count_near(draw(input(Weather::Cloudy, false, 0.5f, 0.5)), rgb(0xfff3cf), 40) / 4);
}

TEST_CASE("an overcast day is darker than a cloudy day and brighter than rain") {
  const double overcast = brightness(draw(input(Weather::Overcast, true, 0.5f)));
  CHECK(overcast < brightness(draw(input(Weather::Cloudy, true, 0.5f))));
  CHECK(overcast > brightness(draw(input(Weather::Rain, true, 0.5f))));
}

TEST_CASE("the moon shows its phase") {
  const int full = count_near(draw(input(Weather::Clear, false, 0.5f, 0.5)), rgb(0xfff3cf), 16);
  const int half = count_near(draw(input(Weather::Clear, false, 0.5f, 0.25)), rgb(0xfff3cf), 16);
  CHECK(full > 3500);
  CHECK(half == doctest::Approx(full / 2).epsilon(0.1));
}

TEST_CASE("sun and moon are behind the mountains when they rise and set") {
  for (float arc : {0.f, 1.f}) {
    CHECK(count_near(draw(input(Weather::Clear, true, arc)), rgb(0xff9466), 10) == 0);
    CHECK(count_near(draw(input(Weather::Clear, false, arc, 0.5)), rgb(0xfff3cf), 10) == 0);
  }
}

TEST_CASE("same input gives the same picture") {
  Scene s;
  const SceneInput in = input(Weather::Snow, true, 0.3f);
  const auto first = draw_with(s, in);
  CHECK(draw_with(s, input(Weather::Storm, false, 0.8f)) != first);
  CHECK(draw_with(s, in) == first);
}

TEST_CASE("strips give the same picture as one piece") {
  for (int w = 0; w < kWeatherCount; ++w)
    for (bool day : {true, false}) {
      CAPTURE(w);
      Scene s;
      const SceneInput in = input(Weather(w), day, 0.4f, 0.4, 14100);  // lightning is on
      const auto whole = draw_with(s, in);
      std::vector<uint16_t> strips(480 * 480);
      for (int y = 0; y < 480; y += 26) {
        const int n = std::min(26, 480 - y);
        std::vector<uint16_t> strip(size_t(480 * n) + 64, 0xBEEF);
        s.draw(strip.data(), y, n);
        CHECK(std::count(strip.end() - 64, strip.end(), 0xBEEF) == 64);
        std::copy(strip.begin(), strip.end() - 64, strips.begin() + y * 480);
      }
      CHECK(strips == whole);
    }
}

TEST_CASE("fade ends match the plain weather") {
  SceneInput in = input(Weather::Storm, true, 0.3f);
  in.previous = Weather::Clear;
  CHECK(draw(in) == draw(input(Weather::Storm, true, 0.3f)));
  in.fade = 0;
  CHECK(draw(in) == draw(input(Weather::Clear, true, 0.3f)));
  in.fade = 0.5f;
  const double mid = brightness(draw(in));
  CHECK(mid < brightness(draw(input(Weather::Clear, true, 0.3f))));
  CHECK(mid > brightness(draw(input(Weather::Storm, true, 0.3f))));
}

TEST_CASE("the backdrop follows time and forecast") {
  Scene s;
  draw_with(s, input(Weather::Clear, true, 0.50f));
  CHECK(draw_with(s, input(Weather::Clear, true, 0.95f)) == draw(input(Weather::Clear, true, 0.95f)));
  const Hill flat = Hill::build(nullptr, 0);
  SceneInput in = input(Weather::Clear, true, 0.95f);
  in.hill = &flat;
  CHECK(draw_with(s, in) == draw(in));
}

TEST_CASE("live light gives the same picture as the stored backdrop") {
  for (int w = 0; w < kWeatherCount; ++w)
    for (float arc : {0.03f, 0.4f, 0.9f})
      for (bool day : {true, false}) {
        CAPTURE(w);
        CAPTURE(arc);
        SceneInput in = input(Weather(w), day, arc);
        in.shade = w == 2 ? .5f : 0;
        const auto stored = draw(in);
        in.live = true;
        Scene s;
        CHECK(draw_with(s, in) == stored);
        std::vector<uint16_t> strips(480 * 480);
        for (int y = 0; y < 480; y += 24) s.draw(&strips[size_t(y * 480)], y, 24);
        CHECK(strips == stored);
      }
}

TEST_CASE("the stored backdrop is right again after live light") {
  Scene s;
  const SceneInput before = input(Weather::Clear, true, 0.5f);
  const auto want = draw_with(s, before);
  const Hill flat = Hill::build(nullptr, 0);
  SceneInput live = input(Weather::Rain, false, 0.2f);
  live.hill = &flat;
  live.live = true;
  draw_with(s, live);
  CHECK(draw_with(s, before) == want);
}

TEST_CASE("lightning is two soft flashes in 14 seconds") {
  Scene s;
  std::vector<double> b;
  for (int i = 0; i < 14 * 30; ++i) {
    b.push_back(brightness(
        draw_with(s, input(Weather::Storm, false, 0.5f, 0.4, uint32_t(i * 1000 / 30)))));
  }
  auto sorted = b;
  std::nth_element(sorted.begin(), sorted.begin() + 210, sorted.end());
  int groups = 0;
  bool lit = false;
  for (double v : b) {
    const bool now = v > sorted[210] * 1.1;
    groups += now && !lit;
    lit = now;
  }
  CHECK(groups == 2);
}

TEST_CASE("still smooth after three weeks") {
  const uint32_t day21 = 21u * 86400 * 1000;
  Scene s;
  const auto a = draw_with(s, input(Weather::Rain, true, 0.5f, 0.4, day21));
  CHECK(draw_with(s, input(Weather::Rain, true, 0.5f, 0.4, day21 + 33)) != a);
}

TEST_CASE("every icon draws something") {
  for (int w = 0; w < kWeatherCount; ++w)
    for (bool day : {true, false}) {
      std::vector<uint16_t> px(60 * 60, 0x0010);
      Canvas c(px.data(), 60, 60);
      draw_icon(c, Weather(w), day, 0.4, false, 30, 30, 1);
      CHECK(std::count(px.begin(), px.end(), 0x0010) < 3500);
      CHECK(px[0] == 0x0010);
    }
}

TEST_CASE("golden pictures") {
  struct Shot {
    const char* name;
    SceneInput in;
  };
  const Shot shots[] = {
      {"clear_dawn", input(Weather::Clear, true, 0.05f)},
      {"clear_morning", input(Weather::Clear, true, 0.3f)},
      {"clear_dusk", input(Weather::Clear, true, 0.95f)},
      {"clear_night_crescent", input(Weather::Clear, false, 0.35f, 0.1)},
      {"clear_night_half", input(Weather::Clear, false, 0.5f, 0.25)},
      {"clear_night_full", input(Weather::Clear, false, 0.7f, 0.5)},
      {"cloudy_day", input(Weather::Cloudy, true, 0.4f)},
      {"cloudy_night", input(Weather::Cloudy, false, 0.4f)},
      {"overcast_day", input(Weather::Overcast, true, 0.4f)},
      {"overcast_night", input(Weather::Overcast, false, 0.4f)},
      {"fog_day", input(Weather::Fog, true, 0.4f)},
      {"fog_night", input(Weather::Fog, false, 0.4f)},
      {"rain_day", input(Weather::Rain, true, 0.4f)},
      {"rain_night", input(Weather::Rain, false, 0.4f)},
      {"snow_day", input(Weather::Snow, true, 0.4f)},
      {"snow_night", input(Weather::Snow, false, 0.4f)},
  };
  for (const Shot& s : shots) {
    CAPTURE(s.name);
    CHECK(golden_difference(s.name, draw(s.in).data()) < 1.5);
  }
}

TEST_CASE("rain and snow fall over the whole screen") {
  for (Weather w : {Weather::Rain, Weather::Storm, Weather::Snow}) {
    CAPTURE(int(w));
    Scene s;
    int moved[4] = {};  // changed pixels in each quarter of the height, left of the clouds' path
    std::vector<uint16_t> before = draw_with(s, input(w, true, 0.4f, 0.4, 1000));
    for (int i = 1; i <= 10; ++i) {
      const auto now = draw_with(s, input(w, true, 0.4f, 0.4, uint32_t(1000 + i * 90)));
      for (int y = 0; y < 480; ++y)
        for (int x = 0; x < 100; ++x) moved[y / 120] += now[size_t(y * 480 + x)] != before[size_t(y * 480 + x)];
      before = now;
    }
    for (int quarter : moved) CHECK(quarter > 100);
  }
}

namespace {
int near_house(const SceneInput& in, Rgb want, int tolerance, int y_from, int y_to) {
  const auto px = draw(in);
  const int ground = int(in.hill->y(66));
  std::vector<uint16_t> area;
  for (int y = ground + y_from; y < ground + y_to; ++y)
    for (int x = 20; x <= 112; ++x) area.push_back(px[size_t(y * 480 + x)]);
  return count_near(area, want, tolerance);
}
}  // namespace

TEST_CASE("the house looks right by day, by night and in snow") {
  const Rgb roof = rgb(0xb8473a), window = rgb(0xffd778);
  CHECK(near_house(input(Weather::Clear, true, 0.5f), roof, 24, -70, 0) > 700);
  CHECK(near_house(input(Weather::Clear, true, 0.5f), window, 24, -70, 0) < 20);
  CHECK(near_house(input(Weather::Clear, false, 0.5f), window, 24, -70, 0) > 60);
  CHECK(near_house(input(Weather::Snow, true, 0.5f), roof, 24, -70, -34) < 60);
  CHECK(near_house(input(Weather::Snow, true, 0.5f), rgb(0xf7fbff), 12, -70, -30) > 700);
  CHECK(near_house(input(Weather::Snow, false, 0.5f), window, 24, -70, 0) > 60);
}

TEST_CASE("clouds and fog pass behind the house") {
  for (Weather w : {Weather::Cloudy, Weather::Overcast, Weather::Fog}) {
    const auto roof_pixel = [&](uint32_t ms) {
      const auto px = draw(input(w, true, 0.5f, 0.4, ms));
      return px[size_t((int(sample_hill().y(66)) - 45) * 480 + 70)];
    };
    const uint16_t first = roof_pixel(0);
    for (uint32_t s = 5; s < 140; s += 5) CHECK(roof_pixel(s * 1000) == first);
  }
}

TEST_CASE("smoke rises from the chimney") {
  Scene s;
  const auto a = draw_with(s, input(Weather::Clear, true, 0.5f, 0.4, 20000));
  const auto b = draw_with(s, input(Weather::Clear, true, 0.5f, 0.4, 21000));
  const int roof = int(sample_hill().y(66)) - 80;
  int changed = 0;
  for (int y = roof - 35; y < roof; ++y)
    for (int x = 75; x < 115; ++x) changed += a[size_t(y * 480 + x)] != b[size_t(y * 480 + x)];
  CHECK(changed > 150);
}

TEST_CASE("white text stays readable when clouds pass behind it") {
  Scene s;
  for (Weather w : {Weather::Cloudy, Weather::Overcast, Weather::Snow}) {
    int worst_temperature = 0, worst_clock = 0;
    for (uint32_t t = 0; t < 400; t += 4) {
      SceneInput in = input(w, true, 0.5f, 0.4, t * 1000);
      in.text_right = 210;
      in.text_bottom = 180;
      s.prepare(in);
      std::vector<uint16_t> px(480 * 190);
      s.draw(px.data(), 0, 190);
      const auto bright = [&](int x0, int y0, int x1, int y1) {
        int n = 0;
        for (int y = y0; y < y1; ++y)
          for (int x = x0; x < x1; ++x) {
            const Rgb c = from_565(px[size_t(y * 480 + x)]);
            n += std::min(c.r, c.b) > 200;  // near white, not blue sky or yellow sun
          }
        return n;
      };
      worst_temperature = std::max(worst_temperature, bright(30, 40, 210, 180));
      worst_clock = std::max(worst_clock, bright(320, 36, 456, 94));
    }
    const bool snow = w == Weather::Snow;
    CAPTURE(snow);
    CHECK(worst_temperature < (snow ? 600 : 20));  // snowflakes are small and move on
    CHECK(worst_clock < (snow ? 250 : 20));
  }
}

// The dark layer behind the details costs too much on the board, so the scene itself turns dark.
TEST_CASE("a shaded scene looks like a scene behind a dark layer") {
  for (int w = 0; w < kWeatherCount; ++w)
    for (bool day : {true, false}) {
      CAPTURE(w);
      CAPTURE(day);
      SceneInput in = input(Weather(w), day, .4f, .4, 14100);  // while the lightning flashes
      std::vector<uint16_t> want = draw(in);
      Canvas(want.data(), 480, 480).vertical_tint(0, 480, kSceneShade, {{0.f, .7f}, {1.f, .7f}});
      in.shade = .7f;
      const std::vector<uint16_t> got = draw(in);
      double sum = 0;
      int far = 0;
      for (size_t i = 0; i < got.size(); ++i) {
        const Rgb a = from_565(got[i]), b = from_565(want[i]);
        const int d = std::max({std::abs(a.r - b.r), std::abs(a.g - b.g), std::abs(a.b - b.b)});
        sum += d;
        far += d > 20;
      }
      CHECK(sum / double(got.size()) < 6);  // one step of a 5-bit channel is 8
      CHECK(far < 100);
    }
}
