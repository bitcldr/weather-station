#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include "astro.h"
#include "forecast.h"
#include "gfx.h"
#include "hill.h"

struct SceneInput {
  astro::SkyState sky;
  double moon_phase;
  bool southern;
  Weather weather, previous;
  float fade;  // 0 shows `previous`, 1 shows `weather`
  uint32_t anim_ms;
  const Hill* hill;
};

struct ScenePalette {
  Rgb sky_top, sky_mid, sky_low;
  Rgb hill[4];  // far to near
  float night;  // 0 day, 1 night
};
ScenePalette scene_palette(float sun_height, Weather w);

// Draws the landscape. Everything that stands still is kept in a second picture (the backdrop).
class Scene {
 public:
  static constexpr int kSize = 480;
  explicit Scene(uint16_t* frame);
  void render(const SceneInput& in);

 private:
  struct Look;
  struct CloudShape {
    int w = 0, h = 0, ox = 0, oy = 0;
    std::vector<uint8_t> body, shadow;
  };
  static Look look_of(Weather w, bool day);
  static CloudShape make_cloud(float scale);
  bool backdrop_is_old(const SceneInput& in) const;
  void draw_backdrop(const SceneInput& in, const ScenePalette& p, const Look& look);

  uint16_t* frame_;
  std::vector<uint16_t> backdrop_;
  std::vector<int16_t> skyline_, front_;
  std::array<CloudShape, 7> clouds_;
  SceneInput drawn_{};
  Hill drawn_hill_{};
  bool drawn_once_ = false;
};
