#include "gfx.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

constexpr uint8_t kBayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

// Pixel numbers from coordinates that can be far outside the canvas.
// The offset replaces std::floor. On the ESP32-S3, floor, square root and division are function
// calls, so no loop over pixels in this file may contain them.
int px_floor(float v) { return int(std::clamp(v, -30000.f, 30000.f) + 32768.f) - 32768; }

int strength(int alpha) { return (alpha * 33) >> 8; }  // 0..255 to 0..32

constexpr uint32_t kFields = 0x07E0F81F, kHalf = 0x02008010;  // half rounds to nearest
uint16_t blend(uint16_t dst, uint16_t src, int a32) {  // blends all three channels at once
  uint32_t d = (dst | uint32_t(dst) << 16) & kFields;
  const uint32_t s = (src | uint32_t(src) << 16) & kFields;
  d = ((d * uint32_t(32 - a32) + s * uint32_t(a32) + kHalf) >> 5) & kFields;
  return uint16_t(d | d >> 16);
}

void put(uint16_t& dst, uint16_t src, int a32) {
  if (a32 >= 32)
    dst = src;
  else if (a32 > 0)
    dst = blend(dst, src, a32);
}

struct Wide {  // color with 8 extra bits per channel
  int r, g, b;
};
Wide widen(Rgb c) { return {c.r << 8, c.g << 8, c.b << 8}; }
Wide between(const Wide& a, const Wide& b, float f) {
  return {a.r + int((b.r - a.r) * f), a.g + int((b.g - a.g) * f), a.b + int((b.b - a.b) * f)};
}
// Plain rounding to 65,536 colors shows bands in a sky, so neighbors round differently.
uint16_t dither(const Wide& c, int d) {
  const int r = std::min((c.r + d * 128) >> 11, 31);
  const int g = std::min((c.g + d * 64) >> 10, 63);
  const int b = std::min((c.b + d * 128) >> 11, 31);
  return uint16_t(r << 11 | g << 5 | b);
}
void dither_row(uint16_t out[4], const Wide& c, int y) {
  for (int i = 0; i < 4; ++i) out[i] = dither(c, kBayer[y & 3][i]);
}

// Repeats four pixels over a row, two pixels per write.
void fill_row(uint16_t* d, int w, const uint16_t p[4]) {
  typedef uint32_t __attribute__((may_alias)) Pair;
  int x = 0;
  if ((reinterpret_cast<uintptr_t>(d) & 3) == 0) {
    const uint32_t a = p[0] | uint32_t(p[1]) << 16, b = p[2] | uint32_t(p[3]) << 16;
    Pair* pair = reinterpret_cast<Pair*>(d);
    for (; x + 4 <= w; x += 4) {
      *pair++ = a;
      *pair++ = b;
    }
  }
  for (; x < w; ++x) d[x] = p[x & 3];
}

}  // namespace

Rgb mix(Rgb a, Rgb b, float f) {
  const auto m = [f](int p, int q) { return uint8_t(std::lround(p + (q - p) * f)); };
  return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b)};
}
uint16_t to_565(Rgb c) { return uint16_t((c.r >> 3) << 11 | (c.g >> 2) << 5 | c.b >> 3); }
Rgb from_565(uint16_t v) {
  const int r = v >> 11, g = v >> 5 & 63, b = v & 31;
  return {uint8_t(r << 3 | r >> 2), uint8_t(g << 2 | g >> 4), uint8_t(b << 3 | b >> 2)};
}

void Canvas::clip_skyline(const int16_t* skyline, int highest) {
  skyline_ = skyline;
  sky_min_ = skyline ? highest : 1 << 30;
}

void Canvas::vertical_gradient(int y0, int y1, std::initializer_list<std::pair<float, Rgb>> stops) {
  const auto* s = stops.begin();
  for (int y = std::max(y0, y0_); y < std::min(y1, y1_); ++y) {
    const float t = float(y - y0) / float(std::max(y1 - y0 - 1, 1));
    while (s + 2 < stops.end() && t > s[1].first) ++s;
    const float f = std::clamp((t - s[0].first) / (s[1].first - s[0].first), 0.f, 1.f);
    uint16_t p[4];
    dither_row(p, between(widen(s[0].second), widen(s[1].second), f), y);
    fill_row(row(y), w_, p);
  }
}

void Canvas::fill_below(const float* top_y, Rgb top, Rgb bottom, int grad_y0, int grad_y1, int end) {
  const auto [highest, lowest] = std::minmax_element(top_y, top_y + w_);
  end = std::min(end, y1_);
  const auto colors = [&](uint16_t out[4], int y) {
    const float f = std::clamp(float(y - grad_y0) / float(std::max(grad_y1 - grad_y0, 1)), 0.f, 1.f);
    dither_row(out, between(widen(top), widen(bottom), f), y);
  };
  // Along the edge it is faster to go down each column than to ask every pixel of a row.
  constexpr int kRows = 16;
  int y = std::max(px_floor(*highest), y0_);
  const int solid = px_floor(*lowest) + 1;  // from here on, whole rows are covered
  while (y < std::min(solid, end)) {
    const int stop = std::min({y + kRows, solid, end});
    uint16_t p[kRows][4];
    for (int i = y; i < stop; ++i) colors(p[i - y], i);
    for (int x = 0; x < w_; ++x) {
      const int edge = px_floor(top_y[x]);
      if (edge >= stop) continue;
      int i = y;
      uint16_t* d = row(y) + x;
      if (edge >= y) {
        i = edge;
        d = row(edge) + x;
        put(*d, p[i - y][x & 3], int((float(edge + 1) - top_y[x]) * 32 + 0.5f));
        ++i;
        d += w_;
      }
      for (; i < stop; ++i, d += w_) *d = p[i - y][x & 3];
    }
    y = stop;
  }
  for (; y < end; ++y) {
    uint16_t p[4];
    colors(p, y);
    fill_row(row(y), w_, p);
  }
}

void Canvas::span(int y, int x0, int x1, uint16_t color, int a32) {
  uint16_t* d = row(y);
  if (y >= sky_min_) {
    for (int x = x0; x < x1; ++x)
      if (y < skyline_[x]) put(d[x], color, a32);
  } else if (a32 >= 32) {
    std::fill(d + x0, d + std::max(x0, x1), color);
  } else if (a32 > 0) {
    for (int x = x0; x < x1; ++x) d[x] = blend(d[x], color, a32);
  }
}

void Canvas::circle(float cx, float cy, float r, Rgb c, uint8_t alpha) {
  line({cx, cy}, {cx, cy}, 2 * r, c, alpha);
}

void Canvas::band(int y0, int y1, Rgb c, uint8_t alpha) {
  const uint16_t color = to_565(c);
  for (int y = std::max(y0, y0_); y < std::min(y1, y1_); ++y) span(y, 0, w_, color, strength(alpha));
}

void Canvas::polygon(const Point* p, int n, Rgb c, uint8_t alpha) {
  if (n < 3 || n > kMaxPolygon) return;
  constexpr int kLines = 4, kFull = 256 / kLines;  // sample lines per pixel row
  const uint16_t color = to_565(c);
  const auto [top, bottom] =
      std::minmax_element(p, p + n, [](Point a, Point b) { return a.y < b.y; });
  if (top->y >= y1_ || bottom->y <= y0_) return;
  float slope[kMaxPolygon];
  for (int i = 0, j = n - 1; i < n; j = i++)
    slope[i] = p[i].y == p[j].y ? 0 : (p[i].x - p[j].x) / (p[i].y - p[j].y);
  uint16_t cover[kMaxWidth];
  const int y0 = std::max(px_floor(top->y), y0_), y1 = std::min(px_floor(bottom->y) + 1, y1_);
  for (int y = y0; y < y1; ++y) {
    std::memset(cover, 0, sizeof(uint16_t) * size_t(w_));
    int left = w_, right = -1;
    for (int k = 0; k < kLines; ++k) {
      const float sy = y + (k + 0.5f) * (1.f / kLines);
      float cross[kMaxPolygon];
      int count = 0;
      for (int i = 0, j = n - 1; i < n; j = i++)
        if ((p[i].y > sy) != (p[j].y > sy))
          cross[count++] = p[j].x + (sy - p[j].y) * slope[i];
      std::sort(cross, cross + count);
      for (int i = 0; i + 1 < count; i += 2) {
        const float a = std::clamp(cross[i], 0.f, float(w_)), b = std::clamp(cross[i + 1], 0.f, float(w_));
        if (b <= a) continue;
        const int ia = int(a), ib = std::min(int(b), w_ - 1);
        left = std::min(left, ia);
        right = std::max(right, ib);
        if (ia == ib) {
          cover[ia] = uint16_t(cover[ia] + int((b - a) * kFull));
          continue;
        }
        cover[ia] = uint16_t(cover[ia] + int((ia + 1 - a) * kFull));
        for (int x = ia + 1; x < ib; ++x) cover[x] = uint16_t(cover[x] + kFull);
        cover[ib] = uint16_t(cover[ib] + int((b - ib) * kFull));
      }
    }
    uint16_t* d = row(y);
    const bool land = y >= sky_min_;
    for (int x = left; x <= right; ++x)
      if (cover[x] && !(land && y >= skyline_[x]))
        put(d[x], color, strength(std::min(cover[x] * (alpha + 1) >> 8, 255)));
  }
}

void Canvas::line(Point a, Point b, float width, Rgb c, uint8_t alpha) {
  const float reach = width * 0.5f + 0.5f;
  if (std::min(a.y, b.y) - reach >= y1_ || std::max(a.y, b.y) + reach <= y0_) return;
  if (std::min(a.x, b.x) - reach >= w_ || std::max(a.x, b.x) + reach <= 0) return;
  const uint16_t color = to_565(c);
  const int full = strength(alpha);
  const float vx = b.x - a.x, vy = b.y - a.y, len2 = vx * vx + vy * vy;
  const float per_len2 = len2 > 1e-6f ? 1 / len2 : 0;
  const float reach2 = reach * reach, inner = std::max(reach - 1, 0.f), inner2 = inner * inner;
  // Coverage falls from 1 to 0 over the last pixel. Squared distances give nearly the same
  // slope as real distances, without a square root.
  const float strength_per_d2 = full * std::min(width, 1.f) / (reach2 - inner2);
  const int x0 = std::max(px_floor(std::min(a.x, b.x) - reach), 0);
  const int x1 = std::min(px_floor(std::max(a.x, b.x) + reach) + 1, w_);
  const int y0 = std::max(px_floor(std::min(a.y, b.y) - reach), y0_);
  const int y1 = std::min(px_floor(std::max(a.y, b.y) + reach) + 1, y1_);
  for (int y = y0; y < y1; ++y) {
    const float qy = y + 0.5f - a.y;
    int solid0 = x1, solid1 = x1;
    if (vy == 0 && qy * qy < inner2 && inner > 2) {  // circles and level lines have a solid middle
      const float half = std::sqrt(inner2 - qy * qy);
      solid0 = std::clamp(px_floor(std::min(a.x, b.x) - half) + 1, x0, x1);
      solid1 = std::clamp(px_floor(std::max(a.x, b.x) + half), solid0, x1);
      span(y, solid0, solid1, color, full);
    }
    uint16_t* d = row(y);
    const bool land = y >= sky_min_;
    for (int x = x0; x < x1; ++x) {
      if (x == solid0 && solid1 > solid0) x = solid1;
      if (x >= x1) break;
      const float qx = x + 0.5f - a.x;
      const float t = std::clamp((qx * vx + qy * vy) * per_len2, 0.f, 1.f);
      const float dx = qx - t * vx, dy = qy - t * vy, dist2 = dx * dx + dy * dy;
      if (dist2 >= reach2 || (land && y >= skyline_[x])) continue;
      const float s = (reach2 - std::max(dist2, inner2)) * strength_per_d2;
      put(d[x], color, int(s + 0.5f));
    }
  }
}

void Canvas::glow(float cx, float cy, float r0, float r1, Rgb c, uint8_t alpha) {
  if (alpha == 0 || cy - r1 >= float(y1_) || cy + r1 < float(y0_)) return;
  constexpr int kSteps = 256;
  uint16_t fade[kSteps + 1];  // strength by squared distance, so no root per pixel
  for (int i = 0; i <= kSteps; ++i) {
    const float r = r1 * std::sqrt(float(i) / kSteps);
    fade[i] = uint16_t(float(alpha) * 32 * std::clamp((r1 - r) / (r1 - r0), 0.f, 1.f));
  }
  const uint16_t color = to_565(c);
  const float scale = kSteps / (r1 * r1);
  const int y0 = std::max(px_floor(cy - r1), y0_), y1 = std::min(px_floor(cy + r1) + 1, y1_);
  for (int y = y0; y < y1; ++y) {
    const float dy = y + 0.5f - cy, rest = r1 * r1 - dy * dy;
    if (rest <= 0) continue;
    const float half = std::sqrt(rest);
    const int x0 = std::max(px_floor(cx - half), 0), x1 = std::min(px_floor(cx + half) + 1, w_);
    uint16_t* d = row(y);
    if (x0 >= x1) continue;
    // The squared distance grows by a step that itself grows evenly, so integers can follow it.
    constexpr float kOne = 1 << 20;
    const float dx = x0 + 0.5f - cx;
    int32_t at = int32_t((dx * dx + dy * dy) * scale * kOne), step = int32_t((2 * dx + 1) * scale * kOne);
    const int32_t grow = int32_t(2 * scale * kOne);
    const uint8_t* bayer = kBayer[y & 3];
    const bool land = y >= sky_min_;
    for (int x = x0; x < x1; ++x, at += step, step += grow) {
      const int i = std::max<int32_t>(at, 0) >> 20;  // rounding can end just below zero
      if (i < kSteps && !(land && y >= skyline_[x])) d[x] = blend(d[x], color, (fade[i] + bayer[x & 3] * 16) >> 8);
    }
  }
}

void Canvas::sprite(const Sprite& s, int x, int y, uint8_t alpha) {
  if (alpha == 0) return;
  const int x0 = std::max(x, 0), x1 = std::min(x + s.w, w_);
  for (int yy = std::max(y, y0_); yy < std::min(y + s.h, y1_); ++yy) {
    const int from = (yy - y) * s.w - x;
    uint16_t* d = row(yy);
    for (int xx = x0; xx < x1; ++xx) {
      const int a = s.alpha[from + xx];
      if (a && !(yy >= sky_min_ && yy >= skyline_[xx]))
        put(d[xx], s.rgb565[from + xx], strength(a * (alpha + 1) >> 8));
    }
  }
}

Mask::Mask(int w, int h, std::vector<uint8_t> alpha) : w_(w), h_(h), alpha_(std::move(alpha)) {
  for (int y = 0; y < h; ++y) {
    first_run_.push_back(uint16_t(runs_.size()));
    const uint8_t* a = &alpha_[size_t(y * w)];
    for (int x = 0; x < w;) {
      const int start = x;
      const bool solid = a[x] == 255;
      if (a[x] == 0) {
        ++x;
        continue;
      }
      while (x < w && a[x] != 0 && (a[x] == 255) == solid) ++x;
      runs_.push_back({int16_t(start), int16_t(x - start), solid});
    }
  }
  first_run_.push_back(uint16_t(runs_.size()));
}

void Canvas::mask(const Mask& m, int x, int y, Rgb c, uint8_t alpha) {
  if (alpha == 0 || x >= w_ || x + m.w_ <= 0) return;
  const uint16_t color = to_565(c);
  const int full = strength(alpha);
  for (int yy = std::max(y, y0_); yy < std::min(y + m.h_, y1_); ++yy) {
    const uint8_t* a = &m.alpha_[size_t((yy - y) * m.w_)];
    uint16_t* d = row(yy);
    const bool land = yy >= sky_min_;
    for (int i = m.first_run_[size_t(yy - y)]; i < m.first_run_[size_t(yy - y + 1)]; ++i) {
      const Mask::Run& r = m.runs_[size_t(i)];
      const int from = std::max(x + r.x, 0), to = std::min(x + r.x + r.length, w_);
      if (r.solid) {
        span(yy, from, to, color, full);
        continue;
      }
      for (int xx = from; xx < to; ++xx)
        if (!(land && yy >= skyline_[xx])) put(d[xx], color, strength(a[xx - x] * (alpha + 1) >> 8));
    }
  }
}

void Canvas::moon(float cx, float cy, float r, double phase, bool mirrored, Rgb lit,
                  uint8_t dark_alpha) {
  if (dark_alpha) circle(cx, cy, r, rgb(0xffffff), dark_alpha);
  const uint16_t color = to_565(lit);
  const float edge = std::cos(float(phase) * 6.2831853f);  // -1 full, 0 half, 1 new
  const bool light_on_right = (phase < 0.5) != mirrored;
  const int y0 = std::max(px_floor(cy - r), y0_), y1 = std::min(px_floor(cy + r) + 1, y1_);
  for (int y = y0; y < y1; ++y) {
    const float dy = y + 0.5f - cy, rest = r * r - dy * dy;
    if (rest <= 0) continue;
    const float half = std::sqrt(rest);
    const float a = light_on_right ? cx + edge * half : cx - half;
    const float b = light_on_right ? cx + half : cx - edge * half;
    const int first = px_floor(a), last = px_floor(b);
    const auto soft = [&](int x, float cover) {
      if (x >= 0 && x < w_) span(y, x, x + 1, color, int(std::clamp(cover, 0.f, 1.f) * 32 + 0.5f));
    };
    if (first == last) {
      soft(first, b - a);
    } else {
      soft(first, float(first + 1) - a);
      soft(last, b - float(last));
      span(y, std::clamp(first + 1, 0, w_), std::clamp(last, 0, w_), color, 32);
    }
  }
}

void Canvas::vertical_tint(int y0, int y1, Rgb c,
                           std::initializer_list<std::pair<float, float>> alpha) {
  const uint16_t color = to_565(c);
  const auto* s = alpha.begin();
  for (int y = std::max(y0, y0_); y < std::min(y1, y1_); ++y) {
    const float t = float(y - y0) / float(std::max(y1 - y0 - 1, 1));
    while (s + 2 < alpha.end() && t > s[1].first) ++s;
    const float f = std::clamp((t - s[0].first) / (s[1].first - s[0].first), 0.f, 1.f);
    const int strength = int((s[0].second + (s[1].second - s[0].second) * f) * 32 * 16);
    int a[4];
    for (int i = 0; i < 4; ++i) a[i] = (strength + kBayer[y & 3][i]) >> 4;
    if (!(a[0] | a[1] | a[2] | a[3])) continue;
    uint16_t* d = row(y);
    if (y >= sky_min_) {
      for (int x = 0; x < w_; ++x)
        if (y < skyline_[x]) put(d[x], color, a[x & 3]);
    } else {
      // The same as blend(), with everything that is equal for the whole row calculated before.
      const uint32_t source = (color | uint32_t(color) << 16) & kFields;
      uint32_t add[4], keep[4];
      for (int i = 0; i < 4; ++i) add[i] = source * uint32_t(a[i]) + kHalf, keep[i] = uint32_t(32 - a[i]);
      for (int x = 0; x < w_; ++x) {
        const uint32_t v = d[x], sum = ((((v | v << 16) & kFields) * keep[x & 3] + add[x & 3]) >> 5) & kFields;
        d[x] = uint16_t(sum | sum >> 16);
      }
    }
  }
}
