#pragma once
#include <cstdint>
#include <initializer_list>
#include <utility>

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

// Anti-aliased drawing into RGB565 pixels in native byte order. No function allocates memory.
class Canvas {
 public:
  static constexpr int kMaxWidth = 480;
  static constexpr int kMaxPolygon = 40;

  Canvas(uint16_t* pixels, int w, int h) : px_(pixels), w_(w), h_(h) {}

  void vertical_gradient(int y0, int y1, std::initializer_list<std::pair<float, Rgb>> stops);
  void vertical_tint(int y0, int y1, Rgb c, std::initializer_list<std::pair<float, float>> alpha);
  void fill_below(const float* top_y, Rgb top, Rgb bottom, int grad_y0, int grad_y1);
  void circle(float cx, float cy, float r, Rgb c, uint8_t alpha = 255);
  void polygon(const Point* p, int n, Rgb c, uint8_t alpha = 255);
  void line(Point a, Point b, float width, Rgb c, uint8_t alpha = 255);
  void glow(float cx, float cy, float r0, float r1, Rgb c, uint8_t alpha);
  void sprite(const Sprite& s, int x, int y, uint8_t alpha = 255);
  void mask(const uint8_t* a8, int w, int h, int x, int y, Rgb c, uint8_t alpha = 255);
  void moon(float cx, float cy, float r, double phase, bool mirrored, Rgb lit, uint8_t dark_alpha);

  // While set, pixels at or below skyline[x] stay unchanged. Null removes the limit.
  void clip_skyline(const int16_t* skyline);

  int width() const { return w_; }
  int height() const { return h_; }

 private:
  uint16_t* row(int y) { return px_ + y * w_; }
  bool visible(int x, int y) const { return y < sky_min_ || y < skyline_[x]; }

  uint16_t* px_;
  int w_, h_;
  const int16_t* skyline_ = nullptr;
  int sky_min_ = 1 << 30;
};
