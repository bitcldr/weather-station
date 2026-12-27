#include "scene.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "house.h"

namespace {

constexpr float kTau = 6.2831853f;
constexpr Rgb kWhite = rgb(0xffffff);

struct Star { float x, y, r, phase; };
struct Drop { float x, y, speed; };
constexpr int kRain = 130;
constexpr float kRainFall = 500;  // from above the top edge to below the bottom edge
struct Pine { float x, h; };
struct Cloud { float x, y, scale, speed; };
constexpr Cloud kClouds[] = {{60, 215, .55f, 5}, {330, 232, .45f, 3.5f}, {300, 150, 1, 6},
                             {420, 175, .85f, 8}, {190, 190, .8f, 7},     {380, 156, 1.1f, 5},
                             {90, 170, .9f, 9}};

struct Scatter {  // the same random layout as the approved mockup
  std::array<Star, 70> stars;
  std::array<Drop, 90> flakes;
  std::array<Pine, 46> pines;
  std::array<Drop, kRain> rain;
  Scatter() {
    uint64_t s = 4242;
    const auto rnd = [&s] { return float(double(s = s * 16807 % 2147483647) / 2147483647); };
    for (Star& v : stars) {
      v.x = rnd() * 480; v.y = rnd() * 270; v.r = 0.7f + rnd() * 1.5f; v.phase = rnd() * kTau;
    }
    for (Drop& v : flakes) {
      v.x = rnd() * 560; v.y = rnd() * 480; v.speed = 0.6f + rnd() * 0.6f;
    }
    for (size_t i = 0; i < pines.size(); ++i) {
      pines[i].x = float(i) * 11 + rnd() * 8; pines[i].h = 10 + rnd() * 13;
    }
    for (Drop& v : rain) {
      v.x = rnd() * (480 + kRainFall * .16f); v.y = rnd() * kRainFall; v.speed = 0.6f + rnd() * 0.6f;
    }
  }
};
// Fetch this once per function, never inside a loop. On the ESP32 every access to a static local
// takes a lock, and that alone once cost 15 ms per frame.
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

constexpr int kPineTop = 260, kPineRows = 90;  // the rows that hold the pine trees

// The first row that a hill with these tops covers in every column.
int covered_from(const std::array<float, Scene::kSize>& top) {
  return int(std::ceil(*std::max_element(top.begin(), top.end()))) + 1;
}

ScenePalette mix(const ScenePalette& a, const ScenePalette& b, float f) {
  ScenePalette r = a;
  r.sky_top = ::mix(a.sky_top, b.sky_top, f);
  r.sky_mid = ::mix(a.sky_mid, b.sky_mid, f);
  r.sky_low = ::mix(a.sky_low, b.sky_low, f);
  for (int i = 0; i < 4; ++i) r.hill[i] = ::mix(a.hill[i], b.hill[i], f);
  return r;
}

constexpr float kHouseX = 66, kHouseScale = 1.12f;  // the scale of the exported pictures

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

struct Scene::Frame {
  ScenePalette palette;
  Look look;
  bool day, southern;
  float shade;
  double moon_phase;
  float moonlight;
  Point orb;
  Rgb orb_color, petal_color, cloud_color[7];
  Point leaf[14][10];
  int cloud_x[7];
  float cloud_fade[7];
  float star_alpha[70];
  float shot;  // 0..1 while a shooting star is visible, else -1
  float flash;  // strength of the lightning, 0 when dark
  float fog_x[5], fog_alpha;
  float ground;  // height of the ground under the house
  // Top of each hill per column. Only the front hill changes. A hill ends where the next one covers
  // it completely, because painting hidden rows costs time.
  std::array<float, kSize> far, forest, middle, front, behind;  // `behind`: far hill, forest and pines
  int far_end, forest_end, middle_end;
  Mask pines;
  Point smoke[6];
  float smoke_radius[6], smoke_alpha[6];
  Point drop[kRain];  // filled only while it rains, like the flakes while it snows
  Point flake[90];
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
    case Weather::Overcast: l.cloud_tint_amount = .3f; clouds = 7; break;
    case Weather::Fog: l.stars = .2f; l.orb = .5f; l.fog = 1; l.mist = .75f; clouds = 3; break;
    case Weather::Rain: l.stars = .06f; l.rain = 1; l.cloud_tint_amount = .55f; clouds = 6; break;
    case Weather::Snow: l.stars = .25f; l.orb = .55f; l.snow = 1; clouds = 5; break;
    case Weather::Storm:
      l.stars = .06f; l.rain = 1; l.storm = 1; clouds = 7;
      l.cloud_tint = rgb(0x4b5470); l.cloud_tint_amount = .75f;
      break;
  }
  if (day) l.stars = 0;
  for (int i = 0; i < clouds; ++i) l.cloud[i] = w == Weather::Clear ? .8f : 1.f;
  return l;
}

// Draws the cloud once with its soft shadow. A live blur is too slow for the board.
Scene::CloudShape Scene::make_cloud(float s) {
  constexpr int kPad = 20, kShadowDrop = 6;
  CloudShape c;
  c.ox = int(62 * s) + kPad;
  c.oy = int(52 * s) + kPad;
  const int w = 2 * c.ox;
  const int h = c.oy + int(30 * s) + kPad + kShadowDrop;
  const size_t size = size_t(w * h);
  std::vector<uint8_t> body(size), shadow(size);
  std::vector<float> blur(size), next(size);
  const struct { float x, y, r; } puffs[] = {{-28, -8, 24}, {6, -20, 32}, {38, -2, 20}};
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      const float px = (x + .5f - c.ox) / s, py = (y + .5f - c.oy) / s;
      float d = std::hypot(px - std::clamp(px, -44.f, 44.f), py - 12) - 18;
      for (const auto& p : puffs) d = std::min(d, std::hypot(px - p.x, py - p.y) - p.r);
      const float cover = unit(.5f - d * s);
      body[size_t(y * w + x)] = alpha(cover);
      if (y + kShadowDrop < h) blur[size_t((y + kShadowDrop) * w + x)] = cover;
    }
  constexpr int kRadius = 5;  // three box blurs look like one Gaussian blur
  for (int pass = 0; pass < 6; ++pass) {
    const bool across = pass % 2 == 0;
    for (int y = 0; y < h; ++y)
      for (int x = 0; x < w; ++x) {
        float sum = 0;
        for (int k = -kRadius; k <= kRadius; ++k) {
          const int xx = across ? x + k : x, yy = across ? y : y + k;
          if (xx >= 0 && xx < w && yy >= 0 && yy < h) sum += blur[size_t(yy * w + xx)];
        }
        next[size_t(y * w + x)] = sum / (2 * kRadius + 1);
      }
    std::swap(blur, next);
  }
  for (size_t i = 0; i < size; ++i) shadow[i] = alpha(blur[i] * .28f * (1 - body[i] / 255.f));
  c.body = Mask(w, h, std::move(body));
  c.shadow = Mask(w, h, std::move(shadow));
  return c;
}

// Radii 0.7 to 3.9 in steps of 0.4, each at four half-pixel positions, because slow snow would
// jump visibly in whole pixels. Rain is too fast for that, so it has only four lengths.
constexpr int kDotSize = 12, kDropW = 12, kDropH = 28, kRadii = 9, kLengths = 4;
constexpr float kMinRadius = .7f, kRadiusStep = .4f, kMinSpeed = .6f, kSpeedRange = .6f;

void Scene::make_stamps() {
  std::array<uint16_t, kDropW * kDropH> px;
  const auto stamp = [&px](int w, int h, auto draw) {
    px.fill(0);
    Canvas c(px.data(), w, h);
    draw(c);
    std::vector<uint8_t> a(size_t(w * h));
    for (size_t i = 0; i < a.size(); ++i) a[i] = from_565(px[i]).g;
    return Mask(w, h, std::move(a));
  };
  for (int i = 0; i < kRadii * 4; ++i)
    dots_.push_back(stamp(kDotSize, kDotSize, [i](Canvas& c) {
      c.circle(5 + (i & 1) * .5f, 5 + (i >> 1 & 1) * .5f, kMinRadius + (i >> 2) * kRadiusStep, kWhite);
    }));
  for (int i = 0; i < kLengths; ++i)
    drops_.push_back(stamp(kDropW, kDropH, [i](Canvas& c) {
      const float speed = kMinSpeed + (i + .5f) * kSpeedRange / kLengths;
      c.line({7, 3}, {4, 3 + 17 * speed}, 2, kWhite);
    }));
}

void Scene::dot(Canvas& c, Point p, float radius, Rgb color, uint8_t alpha) const {
  const int size = std::clamp(int((radius - kMinRadius) * (1 / kRadiusStep) + .5f), 0, kRadii - 1);
  const int x2 = int(p.x * 2 + 100.5f) - 100, y2 = int(p.y * 2 + 100.5f) - 100;  // half pixels
  c.mask(dots_[size_t(size << 2 | (y2 & 1) << 1 | (x2 & 1))], (x2 >> 1) - 5, (y2 >> 1) - 5, color, alpha);
}

Scene::~Scene() = default;
Scene::Scene()
    : f_(std::make_unique<Frame>()),
      backdrop_(size_t(kSize * kSize)),
      skyline_(kSize),
      front_(kSize) {
  for (size_t i = 0; i < clouds_.size(); ++i) clouds_[i] = make_cloud(kClouds[i].scale);
  make_stamps();
  Frame& f = *f_;
  for (size_t x = 0; x < kSize; ++x) {
    f.far[x] = far_hill(float(x));
    f.forest[x] = forest_hill(float(x));
    f.middle[x] = middle_hill(float(x));
    f.behind[x] = std::min(f.far[x], f.forest[x]);
  }
  for (const Pine& t : scatter().pines) {
    const int x0 = std::max(int(t.x - t.h * .3f), 0), x1 = std::min(int(t.x + t.h * .3f), kSize - 1);
    for (int x = x0; x <= x1; ++x)
      f.behind[size_t(x)] = std::min(f.behind[size_t(x)], forest_hill(t.x) + 2 - t.h);
  }
  // All trees have one color, so one mask holds them.
  std::vector<uint16_t> px(size_t(kSize * kPineRows), 0);
  Canvas c(px.data(), kSize, kPineRows, kPineTop);
  for (const Pine& t : scatter().pines) {
    const float base = forest_hill(t.x) + 2;
    const Point tri[] = {{t.x - t.h * .3f, base}, {t.x, base - t.h}, {t.x + t.h * .3f, base}};
    c.polygon(tri, 3, kWhite);
  }
  std::vector<uint8_t> a(px.size());
  for (size_t i = 0; i < a.size(); ++i) a[i] = from_565(px[i]).g;
  f.pines = Mask(kSize, kPineRows, std::move(a));
  f.far_end = covered_from(f.forest);
  f.forest_end = covered_from(f.middle);
}

bool Scene::backdrop_is_old(const SceneInput& in) const {
  const SceneInput& d = drawn_;
  const auto moved = [](float a, float b, float limit) { return std::fabs(a - b) > limit; };
  return !drawn_once_ || in.sky.is_day != d.sky.is_day || moved(in.sky.height, d.sky.height, .002f) ||
         moved(in.sky.arc, d.sky.arc, .002f) || in.weather != d.weather ||
         in.previous != d.previous || in.fade != d.fade || in.arc_shift != d.arc_shift || in.shade != d.shade ||
         moved(float(in.moon_phase), float(d.moon_phase), .002f) ||
         in.hill->differs(drawn_hill_, .25f);
}

// Finds the outline that hides moving objects behind the land.
void Scene::shape_land(const SceneInput& in) {
  Frame& f = *f_;
  for (size_t x = 0; x < kSize; ++x) {
    f.front[x] = in.hill->y(float(x));
    front_[x] = int16_t(f.front[x]);
    skyline_[x] = int16_t(std::min(f.behind[x], f.front[x]));
  }
  f.middle_end = covered_from(f.front);
  // Clouds and fog pass behind the house, so its outline counts as land.
  const int hx = int(kHouseX) - kHouseGroundX, hy = int(f.ground) - kHouseGroundY;
  for (int x = std::max(hx, 0); x < hx + kHouseDay.w; ++x)
    for (int row = 0; row < kHouseGroundY; ++row)
      if (kHouseDay.alpha[row * kHouseDay.w + x - hx] > 127) {
        front_[size_t(x)] = std::min(front_[size_t(x)], int16_t(hy + row));
        skyline_[size_t(x)] = std::min(skyline_[size_t(x)], int16_t(hy + row));
        break;
      }
  front_top_ = *std::min_element(front_.begin(), front_.end());
  skyline_top_ = *std::min_element(skyline_.begin(), skyline_.end());
}

void Scene::paint_backdrop(Canvas& c) const {
  const Frame& f = *f_;
  const ScenePalette& p = f.palette;
  const Look& look = f.look;
  c.vertical_gradient(0, 330, {{0.f, p.sky_top}, {.58f, p.sky_mid}, {1.f, p.sky_low}});

  if (f.day) {
    c.glow(f.orb.x, f.orb.y, 20, 130, ::mix(f.orb_color, kWhite, .3f), alpha(.55f * look.orb));
  } else {
    c.glow(f.orb.x, f.orb.y, 24, 120, rgb(0xfff0cd), alpha((.1f + .34f * f.moonlight) * look.orb));
  }

  c.fill_below(f.far.data(), p.hill[0], p.hill[1], 250, kSize, f.far_end);
  c.fill_below(f.forest.data(), p.hill[1], p.hill[2], 300, kSize, f.forest_end);
  c.mask(f.pines, 0, kPineTop, ::mix(p.hill[1], p.hill[2], .7f));
  c.vertical_tint(290, 370, p.sky_low, {{0.f, 0.f}, {.6f, look.mist}, {1.f, 0.f}});
  c.fill_below(f.middle.data(), p.hill[2], ::mix(p.hill[2], p.hill[3], .6f), 330, kSize, f.middle_end);
  c.fill_below(f.front.data(), p.hill[3], ::mix(p.hill[3], rgb(0), .35f), 320, kSize);

  const int hx = int(kHouseX) - kHouseGroundX, hy = int(f.ground) - kHouseGroundY;
  const float night = p.night, snow = look.snow;
  if (snow < 1) {
    if (night < 1) c.sprite(kHouseDay, hx, hy);
    c.sprite(kHouseNight, hx, hy, alpha(night));
  }
  if (night < 1) c.sprite(kHouseSnowDay, hx, hy, alpha(snow));
  c.sprite(kHouseSnowNight, hx, hy, alpha(snow * night));
  if (f.shade > 0) c.vertical_tint(0, kSize, kSceneShade, {{0.f, f.shade}, {1.f, f.shade}});
}

void Scene::prepare(const SceneInput& in) {
  const Scatter& field = scatter();
  Frame& f = *f_;
  const float e = in.sky.height, night_light = unit(-e * 3), light = unit((e + .25f) / .6f);
  const uint32_t ms = in.anim_ms;
  const ScenePalette& p = f.palette;
  f.day = in.sky.is_day;
  f.southern = in.southern;
  f.shade = in.shade;
  f.moon_phase = in.moon_phase;
  f.moonlight = float(astro::moon_illumination(in.moon_phase));
  f.palette = mix(scene_palette(e, in.previous), scene_palette(e, in.weather), in.fade);
  f.look = Look::mix(look_of(in.previous, f.day), look_of(in.weather, f.day), in.fade);
  const Look& look = f.look;

  f.orb = arc_point(in.sky.arc, f.day ? 220 : 215);
  f.orb.x += in.arc_shift;
  if (f.day) {
    f.orb_color = ::mix(rgb(0xffd34d), rgb(0xff9466), unit(1 - e * 1.8f));
    f.petal_color = ::mix(f.orb_color, rgb(0xffb01f), .5f);
    const float turn = cycle(ms, .06f, kTau), beat = cycle(ms, 1.4f, kTau);
    for (int i = 0; i < 14; ++i) {
      const float a = turn + i * kTau / 14, ca = std::cos(a), sa = std::sin(a);
      const float tip = 56 + 2 * std::sin(beat + i);
      for (int k = 0; k < 10; ++k) {  // two curves: from the base to the tip and back
        const bool back = k >= 5;
        const float t = back ? 1 - (k - 5) / 4.f : k / 4.f, side = back ? 7.f : -7.f;
        const float px = side * (1 - t) * (1 - t) + side * 2 * t * (1 - t);
        const float py = 39 * (1 - t) * (1 - t) + 49 * 2 * t * (1 - t) + tip * t * t;
        f.leaf[i][k] = {f.orb.x + px * ca + py * sa, f.orb.y + px * sa - py * ca};
      }
    }
  } else {
    const float h = f.orb.y / 330;
    const Rgb behind = h < .58f ? ::mix(p.sky_top, p.sky_mid, h / .58f)
                                : ::mix(p.sky_mid, p.sky_low, unit((h - .58f) / .42f));
    f.orb_color = ::mix(behind, rgb(0xfff3cf), look.orb);
  }

  const float twinkle = cycle(ms, 1.3f, kTau);
  for (size_t i = 0; i < field.stars.size(); ++i)
    f.star_alpha[i] =
        night_light * look.stars * (.55f + .45f * std::sin(twinkle + field.stars[i].phase));
  f.shot = cycle(ms, 1, 17) / .9f;
  if (f.shot >= 1 || e > -.3f || in.weather != Weather::Clear) f.shot = -1;

  const Rgb cloud = ::mix(::mix(rgb(0x4d4b92), kWhite, light), look.cloud_tint, look.cloud_tint_amount);
  for (size_t i = 0; i < clouds_.size(); ++i) {
    const float x = std::fmod(kClouds[i].x + cycle(ms, kClouds[i].speed, 660) + 90, 660.f) - 90;
    f.cloud_x[i] = int(std::lround(x)) - clouds_[i].ox;
    const float left = x - 62 * kClouds[i].scale, top = kClouds[i].y - 52 * kClouds[i].scale;
    f.cloud_fade[i] = top < in.text_bottom ? lerp(.22f, 1, unit((left - in.text_right) / 70)) : 1;
    f.cloud_color[i] = ::mix(cloud, p.sky_mid, i % 2 ? .22f : .04f);
  }

  f.flash = look.storm * std::max(1 - cycle(ms, 1, 7) / .28f, 0.f);
  f.fog_alpha = lerp(.13f, .34f, light) * look.fog;
  for (int i = 0; i < 5; ++i) f.fog_x[i] = std::fmod(i * 137 + cycle(ms, 5.f + i * 2, 700), 700.f) - 200;

  const float sway = cycle(ms, .8f, kTau);
  if (look.rain > 0)
    for (size_t i = 0; i < kRain; ++i) {
      const Drop& d = field.rain[i];
      const float fall = std::fmod(d.y + cycle(ms, 430 * d.speed, kRainFall), kRainFall);
      f.drop[i] = {d.x - fall * .16f, fall - 20};
    }
  if (look.snow > 0)
    for (size_t i = 0; i < field.flakes.size(); ++i) {
      const Drop& d = field.flakes[i];
      f.flake[i] = {std::fmod(d.x + std::sin(sway + float(i)) * 13 + 500, 500.f),
                    std::fmod(d.y + cycle(ms, 36 * d.speed, 490), 490.f)};
    }

  f.ground = in.hill->y(kHouseX) - 1;
  for (int i = 0; i < 6; ++i) {
    const float age = std::fmod(cycle(ms, .11f, 1) + i / 6.f, 1.f);
    const float drift = std::sin(cycle(ms, .9f, kTau) + i * 2) * 2.4f * age;
    f.smoke[i] = {kHouseX + (14 + age * 24 + drift) * kHouseScale,
                  f.ground - (70 + age * 38) * kHouseScale};
    f.smoke_radius[i] = (2.4f + age * 7) * kHouseScale;
    f.smoke_alpha[i] = .34f * (1 - age) * unit(age * 6);
  }

  live_ = in.live;
  if (live_) {
    shape_land(in);
    drawn_once_ = false;  // the outline no longer fits the stored backdrop
  } else if (backdrop_is_old(in)) {
    shape_land(in);
    Canvas c(backdrop_.data(), kSize, kSize);
    paint_backdrop(c);
    drawn_ = in;
    drawn_hill_ = *in.hill;
    drawn_once_ = true;
  }
}

void Scene::draw(uint16_t* rows, int y0, int count) const {
  const Scatter& field = scatter();
  const Frame& f = *f_;
  const Look& look = f.look;
  // Dark colors on a dark backdrop give the same picture as a dark layer over everything, but
  // without blending every pixel once more.
  const auto shaded = [&f](Rgb c) { return f.shade > 0 ? ::mix(c, kSceneShade, f.shade) : c; };
  const Rgb white = shaded(kWhite);
  Canvas c(rows, kSize, count, y0);
  if (live_) paint_backdrop(c);
  else std::memcpy(rows, &backdrop_[size_t(y0 * kSize)], size_t(count * kSize) * sizeof(uint16_t));
  c.clip_skyline(skyline_.data(), skyline_top_);

  for (size_t i = 0; i < field.stars.size(); ++i) {
    const Star& s = field.stars[i];
    if (f.star_alpha[i] > .02f) dot(c, {s.x, s.y}, s.r, white, alpha(f.star_alpha[i]));
  }
  if (f.shot >= 0)
    c.line({250 + f.shot * 130, 40 + f.shot * 60}, {220 + f.shot * 130, 26 + f.shot * 60}, 2, white,
           alpha(std::sin(f.shot * kTau / 2) * look.stars));

  if (look.orb > 0 && f.day) {
    for (const auto& leaf : f.leaf) c.polygon(leaf, 10, shaded(f.petal_color), alpha(look.orb));
    c.circle(f.orb.x, f.orb.y, 36, shaded(f.orb_color), alpha(look.orb));
  } else if (look.orb > 0) {
    c.moon(f.orb.x, f.orb.y, 36, f.moon_phase, f.southern, shaded(f.orb_color), alpha(.1f * look.orb));
  }

  for (size_t i = 0; i < clouds_.size(); ++i) {
    if (look.cloud[i] <= 0) continue;
    const CloudShape& s = clouds_[i];
    const int y = int(kClouds[i].y) - s.oy;
    c.mask(s.shadow, f.cloud_x[i], y, shaded(rgb(0x0a1432)), alpha(look.cloud[i] * f.cloud_fade[i]));
    c.mask(s.body, f.cloud_x[i], y, shaded(f.cloud_color[i]), alpha(look.cloud[i] * f.cloud_fade[i]));
  }

  if (f.flash > 0) {
    constexpr Point kBolt[] = {{352, 150}, {334, 200}, {352, 200}, {330, 262}};
    for (int i = 0; i < 3; ++i) c.line(kBolt[i], kBolt[i + 1], 4, shaded(rgb(0xffe28a)), alpha(look.storm));
    c.clip_skyline(nullptr, 0);
    c.vertical_tint(0, kSize, shaded(rgb(0xe1e6ff)), {{0.f, .42f * f.flash}, {1.f, .42f * f.flash}});
  }

  if (look.fog > 0) {
    c.clip_skyline(front_.data(), front_top_);
    for (int i = 0; i < 5; ++i) {
      const float y = 244.5f + i * 24;
      c.line({f.fog_x[i] + 9, y}, {f.fog_x[i] + 201, y}, 17, white, alpha(f.fog_alpha));
    }
  }
  c.clip_skyline(nullptr, 0);

  for (int i = 0; i < 6; ++i)
    c.circle(f.smoke[i].x, f.smoke[i].y, f.smoke_radius[i], white, alpha(f.smoke_alpha[i]));

  const Rgb water = shaded(rgb(0xcde6ff));
  if (look.rain > 0)
    for (size_t i = 0; i < kRain; ++i) {
      const int length = int((field.rain[i].speed - kMinSpeed) * (kLengths / kSpeedRange));
      c.mask(drops_[size_t(std::clamp(length, 0, kLengths - 1))], int(f.drop[i].x) - 7,
             int(f.drop[i].y + 20) - 23, water, alpha(.55f * look.rain));
    }
  if (look.snow > 0)
    for (size_t i = 0; i < field.flakes.size(); ++i)
      dot(c, f.flake[i], 1.3f + field.flakes[i].speed * 2.1f, white, alpha(.92f * look.snow));
}
