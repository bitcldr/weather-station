#pragma once
#include <cstdint>
#include <initializer_list>
#include <utility>
#include <vector>

struct Rgb {
  uint8_t r, g, b;
};
constexpr Rgb rgb(uint32_t hex) { return {uint8_t(hex >> 16), uint8_t(hex >> 8), uint8_t(hex)}; }
Rgb mix(Rgb a, Rgb b, float f);
uint16_t to_565(Rgb c);
Rgb from_565(uint16_t v);

struct Point {
  float x, y;
};

// Same layout as LVGL's RGB565A8 images.
struct Sprite {
  const uint16_t* rgb565;
  const uint8_t* alpha;
  int w, h;
};

// A one-color shape. Knows its empty and solid parts, so that only the soft edge needs blending.
class Mask {
 public:
  Mask() = default;
  Mask(int w, int h, std::vector<uint8_t> alpha);
  int width() const { return w_; }
  int height() const { return h_; }

 private:
  friend class Canvas;
  struct Run {
    int16_t x, length;
    bool solid;
  };
  int w_ = 0, h_ = 0;
  std::vector<uint8_t> alpha_;
  std::vector<Run> runs_;
  std::vector<uint16_t> first_run_;  // per row, plus one end marker
};

// Anti-aliased drawing into RGB565 pixels in native byte order. No function allocates memory.
// The pixels can be a strip of a larger picture: they hold the rows y0 to y0 + rows - 1, and all
// coordinates stay those of the whole picture.
class Canvas {
 public:
  static constexpr int kMaxWidth = 480;
  static constexpr int kMaxPolygon = 40;

  Canvas(uint16_t* pixels, int w, int rows, int y0 = 0)
      : px_(pixels), w_(w), y0_(y0), y1_(y0 + rows) {}

  void vertical_gradient(int y0, int y1, std::initializer_list<std::pair<float, Rgb>> stops);
  void vertical_tint(int y0, int y1, Rgb c, std::initializer_list<std::pair<float, float>> alpha);
  // Fills each column from top_y[x] down to the row before `end`.
  void fill_below(const float* top_y, Rgb top, Rgb bottom, int grad_y0, int grad_y1, int end = 1 << 30);
  void circle(float cx, float cy, float r, Rgb c, uint8_t alpha = 255);
  // Fills the rows y0 to y1 - 1. Much faster than a polygon, because it has no soft edges.
  void band(int y0, int y1, Rgb c, uint8_t alpha);
  void polygon(const Point* p, int n, Rgb c, uint8_t alpha = 255);
  void line(Point a, Point b, float width, Rgb c, uint8_t alpha = 255);
  void glow(float cx, float cy, float r0, float r1, Rgb c, uint8_t alpha);
  void sprite(const Sprite& s, int x, int y, uint8_t alpha = 255);
  void mask(const Mask& m, int x, int y, Rgb c, uint8_t alpha = 255);
  void moon(float cx, float cy, float r, double phase, bool mirrored, Rgb lit, uint8_t dark_alpha);

  // While set, pixels at or below skyline[x] stay unchanged. `highest` is the smallest value in
  // the skyline. Null removes the limit.
  void clip_skyline(const int16_t* skyline, int highest);

 private:
  uint16_t* row(int y) { return px_ + (y - y0_) * w_; }
  // Colors the pixels x0 to x1 - 1 of one row evenly.
  void span(int y, int x0, int x1, uint16_t color, int a32);

  uint16_t* px_;
  int w_, y0_, y1_;
  const int16_t* skyline_ = nullptr;
  int sky_min_ = 1 << 30;
};
