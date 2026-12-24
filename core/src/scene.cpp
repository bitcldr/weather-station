#include "scene.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

constexpr float kTau = 6.2831853f;
constexpr Rgb kWhite = rgb(0xffffff);

struct Star { float x, y, r, phase; };
struct Drop { float x, y, speed; };
struct Pine { float x, h; };
struct Cloud { float x, y, scale, speed; };
constexpr Cloud kClouds[] = {{60, 215, .55f, 5}, {330, 232, .45f, 3.5f}, {300, 120, 1, 6},
                             {420, 175, .85f, 8}, {190, 190, .8f, 7},     {380, 128, 1.1f, 5},
                             {90, 170, .9f, 9}};

struct Scatter {  // the same random layout as the approved mockup
  std::array<Star, 70> stars;
  std::array<Drop, 90> drops;
  std::array<Pine, 46> pines;
  Scatter() {
    uint64_t s = 4242;
    const auto rnd = [&s] { return float(double(s = s * 16807 % 2147483647) / 2147483647); };
    for (Star& v : stars) {
      v.x = rnd() * 480; v.y = rnd() * 270; v.r = 0.7f + rnd() * 1.5f; v.phase = rnd() * kTau;
    }
    for (Drop& v : drops) {
      v.x = rnd() * 560; v.y = rnd() * 480; v.speed = 0.6f + rnd() * 0.6f;
    }
    for (size_t i = 0; i < pines.size(); ++i) {
      pines[i].x = float(i) * 11 + rnd() * 8; pines[i].h = 10 + rnd() * 13;
    }
  }
};
const Scatter& scatter() {
  static const Scatter s;
  return s;
}

float far_hill(float x) {
  return 282 - 26 * std::sin(x / 71 + .6f) - 17 * std::sin(x / 33 + 2) - 6 * std::sin(x / 13);
}
float forest_hill(float x) { return 318 - 20 * std::sin(x / 90 + 3.4f) - 7 * std::sin(x / 37); }
float middle_hill(float x) { return 352 - 24 * std::sin(x / 115 + .3f) - 5 * std::sin(x / 40 + 1); }

float unit(float v) { return std::clamp(v, 0.f, 1.f); }
float lerp(float a, float b, float f) { return a + (b - a) * f; }
uint8_t alpha(float v) { return uint8_t(unit(v) * 255 + 0.5f); }

// Position in a repeating motion. Works in milliseconds, because seconds in a float lose
// precision after some hours and the rain would start to jerk.
float cycle(uint32_t ms, float per_second, float length) {
  return float(std::fmod(double(ms) * 0.001 * double(per_second), double(length)));
}

ScenePalette mix(const ScenePalette& a, const ScenePalette& b, float f) {
  ScenePalette r = a;
  r.sky_top = ::mix(a.sky_top, b.sky_top, f);
  r.sky_mid = ::mix(a.sky_mid, b.sky_mid, f);
  r.sky_low = ::mix(a.sky_low, b.sky_low, f);
  for (int i = 0; i < 4; ++i) r.hill[i] = ::mix(a.hill[i], b.hill[i], f);
  return r;
}

constexpr float kHorizon = 330;  // low enough to hide the sun behind the mountains
Point arc_point(float arc, float height) {
  return {165 + arc * 265, kHorizon - std::sin(arc * kTau / 2) * height};
}

}  // namespace

// Amounts that can be mixed while one weather fades into another.
struct Scene::Look {
  float stars, orb, rain, snow, fog, storm, mist;
  float cloud[7];
  Rgb cloud_tint;
  float cloud_tint_amount;

  static Look mix(const Look& a, const Look& b, float f) {
    Look r = a;
    for (auto m : {&Look::stars, &Look::orb, &Look::rain, &Look::snow, &Look::fog, &Look::storm,
                   &Look::mist, &Look::cloud_tint_amount})
      r.*m = lerp(a.*m, b.*m, f);
    for (int i = 0; i < 7; ++i) r.cloud[i] = lerp(a.cloud[i], b.cloud[i], f);
    r.cloud_tint = ::mix(a.cloud_tint, b.cloud_tint, f);
    return r;
  }
};

Scene::Look Scene::look_of(Weather w, bool day) {
  Look l{};
  int clouds = 0;
  l.mist = 0.3f;
  l.cloud_tint = rgb(0x8fa6bd);
  l.cloud_tint_amount = 0.05f;
  switch (w) {
    case Weather::Clear: l.stars = 1; l.orb = 1; clouds = 2; break;
    case Weather::Cloudy: l.stars = .55f; l.orb = .95f; clouds = 5; break;
    case Weather::Fog: l.stars = .2f; l.orb = .5f; l.fog = 1; l.mist = .75f; clouds = 3; break;
    case Weather::Rain: l.stars = .06f; l.rain = 1; l.cloud_tint_amount = .55f; clouds = 6; break;
    case Weather::Snow: l.stars = .25f; l.orb = .55f; l.snow = 1; clouds = 5; break;
    case Weather::Storm:
      l.stars = .06f; l.rain = 1; l.storm = 1; clouds = 7;
      l.cloud_tint = rgb(0x4b5470); l.cloud_tint_amount = .75f;
      break;
  }
  if (day) l.stars = 0;
  for (int i = 0; i < clouds; ++i) l.cloud[i] = w == Weather::Clear ? .8f : .96f;
  return l;
}

// Draws the cloud once with its soft shadow. A live blur is too slow for the board.
Scene::CloudShape Scene::make_cloud(float s) {
  constexpr int kPad = 20, kShadowDrop = 6;
  CloudShape c;
  c.ox = int(62 * s) + kPad;
  c.oy = int(52 * s) + kPad;
  c.w = 2 * c.ox;
  c.h = c.oy + int(30 * s) + kPad + kShadowDrop;
  const size_t size = size_t(c.w * c.h);
  c.body.resize(size);
  std::vector<float> blur(size), next(size);
  const struct { float x, y, r; } puffs[] = {{-28, -8, 24}, {6, -20, 32}, {38, -2, 20}};
  for (int y = 0; y < c.h; ++y)
    for (int x = 0; x < c.w; ++x) {
      const float px = (x + .5f - c.ox) / s, py = (y + .5f - c.oy) / s;
      float d = std::hypot(px - std::clamp(px, -44.f, 44.f), py - 12) - 18;
      for (const auto& p : puffs) d = std::min(d, std::hypot(px - p.x, py - p.y) - p.r);
      const float cover = unit(.5f - d * s);
      c.body[size_t(y * c.w + x)] = alpha(cover);
      if (y + kShadowDrop < c.h) blur[size_t((y + kShadowDrop) * c.w + x)] = cover;
    }
  constexpr int kRadius = 5;  // three box blurs look like one Gaussian blur
  for (int pass = 0; pass < 6; ++pass) {
    const bool across = pass % 2 == 0;
    for (int y = 0; y < c.h; ++y)
      for (int x = 0; x < c.w; ++x) {
        float sum = 0;
        for (int k = -kRadius; k <= kRadius; ++k) {
          const int xx = across ? x + k : x, yy = across ? y : y + k;
          if (xx >= 0 && xx < c.w && yy >= 0 && yy < c.h) sum += blur[size_t(yy * c.w + xx)];
        }
        next[size_t(y * c.w + x)] = sum / (2 * kRadius + 1);
      }
    std::swap(blur, next);
  }
  c.shadow.resize(size);
  for (size_t i = 0; i < size; ++i) c.shadow[i] = alpha(blur[i] * .28f * (1 - c.body[i] / 255.f));
  return c;
}

Scene::Scene(uint16_t* frame)
    : frame_(frame), backdrop_(size_t(kSize * kSize)), skyline_(kSize), front_(kSize) {
  for (size_t i = 0; i < clouds_.size(); ++i) clouds_[i] = make_cloud(kClouds[i].scale);
}

bool Scene::backdrop_is_old(const SceneInput& in) const {
  const SceneInput& d = drawn_;
  const auto moved = [](float a, float b, float limit) { return std::fabs(a - b) > limit; };
  return !drawn_once_ || in.sky.is_day != d.sky.is_day || moved(in.sky.height, d.sky.height, .002f) ||
         moved(in.sky.arc, d.sky.arc, .002f) || in.weather != d.weather ||
         in.previous != d.previous || in.fade != d.fade ||
         moved(float(in.moon_phase), float(d.moon_phase), .002f) ||
         in.hill->differs(drawn_hill_, .25f);
}

void Scene::draw_backdrop(const SceneInput& in, const ScenePalette& p, const Look& look) {
  Canvas c(backdrop_.data(), kSize, kSize);
  c.vertical_gradient(0, 330, {{0.f, p.sky_top}, {.58f, p.sky_mid}, {1.f, p.sky_low}});

  if (in.sky.is_day) {
    const Point s = arc_point(in.sky.arc, 220);
    const Rgb color = ::mix(rgb(0xffd34d), rgb(0xff9466), unit(1 - in.sky.height * 1.8f));
    c.glow(s.x, s.y, 20, 130, ::mix(color, kWhite, .3f), alpha(.55f * look.orb));
  } else {
    const Point m = arc_point(in.sky.arc, 215);
    const float light = float(astro::moon_illumination(in.moon_phase));
    c.glow(m.x, m.y, 24, 120, rgb(0xfff0cd), alpha((.1f + .34f * light) * look.orb));
  }

  std::array<float, kSize> y;
  std::array<float, kSize> top;
  const auto hill = [&](auto shape, Rgb near, Rgb far, int grad) {
    for (int x = 0; x < kSize; ++x) y[size_t(x)] = shape(float(x));
    c.fill_below(y.data(), near, far, grad, kSize);
  };
  hill(far_hill, p.hill[0], p.hill[1], 250);
  top = y;
  hill(forest_hill, p.hill[1], p.hill[2], 300);
  const Rgb pine = ::mix(p.hill[1], p.hill[2], .7f);
  for (const Pine& t : scatter().pines) {
    const float base = forest_hill(t.x) + 2;
    const Point tri[] = {{t.x - t.h * .3f, base}, {t.x, base - t.h}, {t.x + t.h * .3f, base}};
    c.polygon(tri, 3, pine);
    for (int x = std::max(int(t.x - t.h * .3f), 0); x <= std::min(int(t.x + t.h * .3f), kSize - 1); ++x)
      top[size_t(x)] = std::min(top[size_t(x)], base - t.h);
  }
  for (size_t x = 0; x < kSize; ++x) top[x] = std::min(top[x], y[x]);
  c.vertical_tint(290, 370, p.sky_low, {{0.f, 0.f}, {.6f, look.mist}, {1.f, 0.f}});
  hill(middle_hill, p.hill[2], ::mix(p.hill[2], p.hill[3], .6f), 330);
  hill([&](float x) { return in.hill->y(x); }, p.hill[3], ::mix(p.hill[3], rgb(0), .35f), 320);
  for (size_t x = 0; x < kSize; ++x) {
    front_[x] = int16_t(y[x]);
    skyline_[x] = int16_t(std::min(top[x], y[x]));
  }
}

void Scene::render(const SceneInput& in) {
  const bool day = in.sky.is_day;
  const float e = in.sky.height, night_light = unit(-e * 3);
  const ScenePalette p = mix(scene_palette(e, in.previous), scene_palette(e, in.weather), in.fade);
  const Look look = Look::mix(look_of(in.previous, day), look_of(in.weather, day), in.fade);

  if (backdrop_is_old(in)) {
    draw_backdrop(in, p, look);
    drawn_ = in;
    drawn_hill_ = *in.hill;
    drawn_once_ = true;
  }
  std::memcpy(frame_, backdrop_.data(), backdrop_.size() * sizeof(uint16_t));

  Canvas c(frame_, kSize, kSize);
  c.clip_skyline(skyline_.data());

  if (look.stars * night_light > .02f) {
    const float t = cycle(in.anim_ms, 1.3f, kTau);
    for (const Star& s : scatter().stars) {
      const float a = night_light * look.stars * (.55f + .45f * std::sin(t + s.phase));
      if (a > .02f) c.circle(s.x, s.y, s.r, kWhite, alpha(a));
    }
    const float shot = cycle(in.anim_ms, 1, 17) / .9f;
    if (shot < 1 && e < -.3f && in.weather == Weather::Clear)
      c.line({250 + shot * 130, 40 + shot * 60}, {220 + shot * 130, 26 + shot * 60}, 2, kWhite,
             alpha(std::sin(shot * kTau / 2) * look.stars));
  }

  if (look.orb > 0) {
    if (day) {
      const Point s = arc_point(in.sky.arc, 220);
      const Rgb color = ::mix(rgb(0xffd34d), rgb(0xff9466), unit(1 - e * 1.8f));
      const Rgb petal = ::mix(color, rgb(0xffb01f), .5f);
      const float turn = cycle(in.anim_ms, .06f, kTau), beat = cycle(in.anim_ms, 1.4f, kTau);
      for (int i = 0; i < 14; ++i) {
        const float a = turn + i * kTau / 14, ca = std::cos(a), sa = std::sin(a);
        const float tip = 56 + 2 * std::sin(beat + i);
        Point leaf[10];
        for (int k = 0; k < 10; ++k) {  // two curves from the base to the tip and back
          const bool back = k >= 5;
          const float t = back ? 1 - (k - 5) / 4.f : k / 4.f, side = back ? 7.f : -7.f;
          const float px = side * (1 - t) * (1 - t) + side * 2 * t * (1 - t);
          const float py = 39 * (1 - t) * (1 - t) + 49 * 2 * t * (1 - t) + tip * t * t;
          leaf[k] = {s.x + px * ca + py * sa, s.y + px * sa - py * ca};
        }
        c.polygon(leaf, 10, petal, alpha(look.orb));
      }
      c.circle(s.x, s.y, 36, color, alpha(look.orb));
    } else {
      const Point m = arc_point(in.sky.arc, 215);
      const float h = m.y / 330;
      const Rgb behind = h < .58f ? ::mix(p.sky_top, p.sky_mid, h / .58f)
                                  : ::mix(p.sky_mid, p.sky_low, unit((h - .58f) / .42f));
      c.moon(m.x, m.y, 36, in.moon_phase, in.southern, ::mix(behind, rgb(0xfff3cf), look.orb),
             alpha(.1f * look.orb));
    }
  }

  const float light = unit((e + .25f) / .6f);
  const Rgb cloud = ::mix(::mix(rgb(0x4d4b92), kWhite, light), look.cloud_tint, look.cloud_tint_amount);
  for (size_t i = 0; i < clouds_.size(); ++i) {
    if (look.cloud[i] <= 0) continue;
    const Cloud& k = kClouds[i];
    const CloudShape& shape = clouds_[i];
    const float x = std::fmod(k.x + cycle(in.anim_ms, k.speed, 660) + 90, 660.f) - 90;
    const int px = int(std::lround(x)) - shape.ox, py = int(k.y) - shape.oy;
    c.mask(shape.shadow.data(), shape.w, shape.h, px, py, rgb(0x0a1432), alpha(look.cloud[i]));
    c.mask(shape.body.data(), shape.w, shape.h, px, py, ::mix(cloud, p.sky_mid, i % 2 ? .22f : .04f),
           alpha(look.cloud[i]));
  }

  const float flash = cycle(in.anim_ms, 1, 7) / .28f;
  if (look.storm > 0 && flash < 1) {
    const Point bolt[] = {{352, 150}, {334, 200}, {352, 200}, {330, 262}};
    for (int i = 0; i < 3; ++i) c.line(bolt[i], bolt[i + 1], 4, rgb(0xffe28a), alpha(look.storm));
    c.clip_skyline(nullptr);
    const float a = .42f * (1 - flash) * look.storm;
    c.vertical_tint(0, kSize, rgb(0xe1e6ff), {{0.f, a}, {1.f, a}});
  }

  if (look.fog > 0) {
    c.clip_skyline(front_.data());
    for (int i = 0; i < 5; ++i) {
      const float x = std::fmod(i * 137 + cycle(in.anim_ms, 5.f + i * 2, 700), 700.f) - 200;
      const float y = 244.5f + i * 24;
      c.line({x + 9, y}, {x + 201, y}, 17, kWhite, alpha(lerp(.13f, .34f, light) * look.fog));
    }
  }
  c.clip_skyline(nullptr);

  if (look.rain > 0)
    for (const Drop& d : scatter().drops) {
      const float fall = std::fmod(d.y + cycle(in.anim_ms, 430 * d.speed, 340), 340.f);
      const float x = d.x - fall * .16f, y = 150 + fall;
      c.line({x, y}, {x - 3, y + 17 * d.speed}, 2, rgb(0xcde6ff), alpha(.55f * look.rain));
    }
  if (look.snow > 0) {
    const float sway = cycle(in.anim_ms, .8f, kTau);
    for (size_t i = 0; i < scatter().drops.size(); ++i) {
      const Drop& d = scatter().drops[i];
      const float y = std::fmod(d.y + cycle(in.anim_ms, 36 * d.speed, 490), 490.f);
      c.circle(std::fmod(d.x + std::sin(sway + float(i)) * 13 + 500, 500.f), y, 1.3f + d.speed * 2.1f,
               kWhite, alpha(.92f * look.snow));
    }
  }
}
