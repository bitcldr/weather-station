#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include "astro.h"
#include "forecast.h"
#include "gfx.h"
#include "hill.h"

constexpr Rgb kSceneShade = rgb(0x0c183a);

struct SceneInput {
  astro::SkyState sky;
  double moon_phase;
  bool southern;
  Weather weather, previous;
  float fade;  // 0 shows `previous`, 1 shows `weather`
  uint32_t anim_ms;
  const Hill* hill;
  float arc_shift = 0;  // moves the sun and moon right, away from a long temperature
  int text_right = 0, text_bottom = 0;  // clouds turn faint in the corner behind white text
  float shade = 0;  // 0..1, how much of kSceneShade covers the scene behind other text
  bool live = false;  // the light changes in every frame, so a stored backdrop saves nothing
};

struct ScenePalette {
  Rgb sky_top, sky_mid, sky_low;
  Rgb hill[4];  // far to near
  float night;  // 0 day, 1 night
};
ScenePalette scene_palette(float sun_height, Weather w);

// Draws the landscape. Call prepare() once per frame, then draw() for each strip of rows.
// Everything that stands still is kept in a picture of its own (the backdrop). In live light, that
// part is painted straight into the strips, because the memory of the backdrop is slow to write.
class Scene {
 public:
  static constexpr int kSize = 480;
  Scene();
  ~Scene();
  void prepare(const SceneInput& in);
  void draw(uint16_t* rows, int y0, int count) const;

 private:
  struct Look;
  struct Frame;  // positions and colors of the moving parts for one frame
  struct CloudShape {
    int ox = 0, oy = 0;
    Mask body, shadow;
  };
  static Look look_of(Weather w, bool day);
  static CloudShape make_cloud(float scale);
  void make_stamps();
  void dot(Canvas& c, Point p, float radius, Rgb color, uint8_t alpha) const;
  bool backdrop_is_old(const SceneInput& in) const;
  void shape_land(const SceneInput& in);
  void paint_backdrop(Canvas& c) const;

  std::unique_ptr<Frame> f_;
  std::vector<uint16_t> backdrop_;
  std::vector<int16_t> skyline_, front_;
  int skyline_top_ = 0, front_top_ = 0;
  std::array<CloudShape, 7> clouds_;
  std::vector<Mask> dots_, drops_;  // stars, snowflakes and raindrops, drawn once and then stamped
  SceneInput drawn_{};
  Hill drawn_hill_{};
  bool drawn_once_ = false, live_ = false;
};
