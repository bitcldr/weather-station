#include <algorithm>

#include "scene.h"

namespace {

struct Key {
  float height;
  uint32_t color[7];  // sky top, middle, low, then hills far to near
};
constexpr Key kKeys[] = {
    {-0.40f, {0x0a1038, 0x26297a, 0x5b4ba6, 0x3f3b8c, 0x2b2d70, 0x1c2153, 0x11163a}},
    {-0.08f, {0x1c2670, 0x8a4b9e, 0xee8b80, 0x7d4c93, 0x573f77, 0x36305f, 0x1c2044}},
    {0.14f, {0x3f78cc, 0xe5a5ae, 0xffd49a, 0xc58aa6, 0x8d6b98, 0x54707a, 0x29504e}},
    {0.50f, {0x1f74d4, 0x62b4ee, 0xcfeef2, 0x8dbcdc, 0x63a3a6, 0x3f8a68, 0x20654a}},
    {1.00f, {0x1a6fd2, 0x5cb2f0, 0xd4f1f4, 0x8fc0e0, 0x62a8a6, 0x3f9168, 0x1f6a4a}}};
constexpr int kKeyCount = int(std::size(kKeys));

float grayness(Weather w) {
  switch (w) {
    case Weather::Clear: return 0;
    case Weather::Cloudy: return 0.42f;
    case Weather::Overcast: return 0.60f;
    case Weather::Fog: return 0.55f;
    case Weather::Rain: return 0.68f;
    case Weather::Snow: return 0.40f;
    case Weather::Storm: return 0.80f;
  }
  return 0;
}

}  // namespace

ScenePalette scene_palette(float height, Weather w) {
  int i = 0;
  while (i < kKeyCount - 2 && height > kKeys[i + 1].height) ++i;
  const Key &a = kKeys[i], &b = kKeys[i + 1];
  const float f = std::clamp((height - a.height) / (b.height - a.height), 0.f, 1.f);
  const float light = std::clamp((height + 0.25f) / 0.6f, 0.f, 1.f);
  const bool storm = w == Weather::Storm;
  const Rgb gray = mix(rgb(storm ? 0x20223a : 0x1c2648), rgb(storm ? 0x5a6480 : 0x8299ae), light);

  Rgb c[7];
  for (int k = 0; k < 7; ++k) {
    c[k] = mix(rgb(a.color[k]), rgb(b.color[k]), f);
    c[k] = mix(c[k], gray, grayness(w) * (k < 3 ? 1.f : 0.62f));
    if (w == Weather::Snow && k >= 3) {
      constexpr float kCover[] = {0.55f, 0.6f, 0.66f, 0.72f};
      // The near hill stays darker than snow, because white text stands on it.
      const Rgb white = k == 6 ? rgb(0x2c4a78) : mix(rgb(0x5a68a4), rgb(0xf3f8fc), light);
      c[k] = mix(c[k], white, kCover[k - 3]);
    }
  }
  return {c[0], c[1], c[2], {c[3], c[4], c[5], c[6]}, std::clamp((0.12f - height) / 0.3f, 0.f, 1.f)};
}
