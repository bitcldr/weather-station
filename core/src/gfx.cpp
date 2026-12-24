#include "gfx.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

constexpr uint8_t kBayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

// Pixel numbers from coordinates that can be far outside the canvas.
int px_floor(float v) { return int(std::floor(std::clamp(v, -30000.f, 30000.f))); }

int strength(int alpha) { return (alpha * 33) >> 8; }  // 0..255 to 0..32

uint16_t blend(uint16_t dst, uint16_t src, int a32) {  // blends all three channels at once
  constexpr uint32_t kFields = 0x07E0F81F, kHalf = 0x02008010;  // half rounds to nearest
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

void Canvas::clip_skyline(const int16_t* skyline) {
  skyline_ = skyline;
  sky_min_ = skyline ? *std::min_element(skyline, skyline + w_) : 1 << 30;
}

void Canvas::vertical_gradient(int y0, int y1, std::initializer_list<std::pair<float, Rgb>> stops) {
  const auto* s = stops.begin();
  for (int y = std::max(y0, 0); y < std::min(y1, h_); ++y) {
    const float t = float(y - y0) / float(std::max(y1 - y0 - 1, 1));
    while (s + 2 < stops.end() && t > s[1].first) ++s;
    const float f = std::clamp((t - s[0].first) / (s[1].first - s[0].first), 0.f, 1.f);
    uint16_t p[4];
    dither_row(p, between(widen(s[0].second), widen(s[1].second), f), y);
    uint16_t* d = row(y);
    for (int x = 0; x < w_; ++x) d[x] = p[x & 3];
  }
}

void Canvas::fill_below(const float* top_y, Rgb top, Rgb bottom, int grad_y0, int grad_y1) {
  const float highest = *std::min_element(top_y, top_y + w_);
  for (int y = std::clamp(px_floor(highest), 0, h_); y < h_; ++y) {
    const float f = std::clamp(float(y - grad_y0) / float(std::max(grad_y1 - grad_y0, 1)), 0.f, 1.f);
    uint16_t p[4];
    dither_row(p, between(widen(top), widen(bottom), f), y);
    uint16_t* d = row(y);
    for (int x = 0; x < w_; ++x) {
      const float cover = float(y + 1) - top_y[x];
      if (cover >= 1)
        d[x] = p[x & 3];
      else if (cover > 0)
        put(d[x], p[x & 3], int(cover * 32 + 0.5f));
    }
  }
}

void Canvas::circle(float cx, float cy, float r, Rgb c, uint8_t alpha) {
  const uint16_t color = to_565(c);
  const int full = strength(alpha);
  const float outer = r + 0.5f, inner = std::max(r - 0.5f, 0.f);
  const int y0 = std::max(px_floor(cy - outer), 0), y1 = std::min(px_floor(cy + outer) + 1, h_);
  for (int y = y0; y < y1; ++y) {
    const float dy = y + 0.5f - cy, dy2 = dy * dy;
    if (dy2 >= outer * outer) continue;
    const float half = std::sqrt(outer * outer - dy2);
    const float solid = dy2 < inner * inner ? std::sqrt(inner * inner - dy2) : -1;
    const int x0 = std::max(px_floor(cx - half), 0), x1 = std::min(px_floor(cx + half) + 1, w_);
    uint16_t* d = row(y);
    for (int x = x0; x < x1; ++x) {
      if (!visible(x, y)) continue;
      const float dx = x + 0.5f - cx;
      if (std::fabs(dx) <= solid) {
        put(d[x], color, full);
      } else {
        const float cover = std::clamp(outer - std::sqrt(dx * dx + dy2), 0.f, 1.f);
        put(d[x], color, int(cover * float(full) + 0.5f));
      }
    }
  }
}

void Canvas::polygon(const Point* p, int n, Rgb c, uint8_t alpha) {
  if (n < 3 || n > kMaxPolygon) return;
  constexpr int kLines = 4, kFull = 256 / kLines;  // sample lines per pixel row
  const uint16_t color = to_565(c);
  const auto [top, bottom] =
      std::minmax_element(p, p + n, [](Point a, Point b) { return a.y < b.y; });
  uint16_t cover[kMaxWidth];
  const int y0 = std::max(px_floor(top->y), 0), y1 = std::min(px_floor(bottom->y) + 1, h_);
  for (int y = y0; y < y1; ++y) {
    std::memset(cover, 0, sizeof(uint16_t) * size_t(w_));
    int left = w_, right = -1;
    for (int k = 0; k < kLines; ++k) {
      const float sy = y + (k + 0.5f) / kLines;
      float cross[kMaxPolygon];
      int count = 0;
      for (int i = 0, j = n - 1; i < n; j = i++)
        if ((p[i].y > sy) != (p[j].y > sy))
          cross[count++] = p[j].x + (sy - p[j].y) / (p[i].y - p[j].y) * (p[i].x - p[j].x);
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
    for (int x = left; x <= right; ++x)
      if (cover[x] && visible(x, y))
        put(d[x], color, strength(std::min(cover[x] * (alpha + 1) >> 8, 255)));
  }
}

void Canvas::line(Point a, Point b, float width, Rgb c, uint8_t alpha) {
  const uint16_t color = to_565(c);
  const float full = float(strength(alpha)), reach = width / 2 + 0.5f;
  const float vx = b.x - a.x, vy = b.y - a.y, len2 = std::max(vx * vx + vy * vy, 1e-6f);
  const int x0 = std::max(px_floor(std::min(a.x, b.x) - reach), 0);
  const int x1 = std::min(px_floor(std::max(a.x, b.x) + reach) + 1, w_);
  const int y0 = std::max(px_floor(std::min(a.y, b.y) - reach), 0);
  const int y1 = std::min(px_floor(std::max(a.y, b.y) + reach) + 1, h_);
  for (int y = y0; y < y1; ++y) {
    uint16_t* d = row(y);
    for (int x = x0; x < x1; ++x) {
      const float qx = x + 0.5f - a.x, qy = y + 0.5f - a.y;
      const float t = std::clamp((qx * vx + qy * vy) / len2, 0.f, 1.f);
      const float dx = qx - t * vx, dy = qy - t * vy, dist2 = dx * dx + dy * dy;
      if (dist2 >= reach * reach || !visible(x, y)) continue;
      const float cover = std::min(reach - std::sqrt(dist2), std::min(width, 1.f));
      put(d[x], color, int(cover * full + 0.5f));
    }
  }
}

void Canvas::glow(float cx, float cy, float r0, float r1, Rgb c, uint8_t alpha) {
  constexpr int kSteps = 256;
  uint16_t fade[kSteps + 1];  // strength by squared distance, so no root per pixel
  for (int i = 0; i <= kSteps; ++i) {
    const float r = r1 * std::sqrt(float(i) / kSteps);
    fade[i] = uint16_t(float(alpha) * 32 * std::clamp((r1 - r) / (r1 - r0), 0.f, 1.f));
  }
  const uint16_t color = to_565(c);
  const float scale = kSteps / (r1 * r1);
  const int y0 = std::max(px_floor(cy - r1), 0), y1 = std::min(px_floor(cy + r1) + 1, h_);
  for (int y = y0; y < y1; ++y) {
    const float dy = y + 0.5f - cy, rest = r1 * r1 - dy * dy;
    if (rest <= 0) continue;
    const float half = std::sqrt(rest);
    const int x0 = std::max(px_floor(cx - half), 0), x1 = std::min(px_floor(cx + half) + 1, w_);
    uint16_t* d = row(y);
    for (int x = x0; x < x1; ++x) {
      if (!visible(x, y)) continue;
      const float dx = x + 0.5f - cx;
      const int i = int((dx * dx + dy * dy) * scale);
      if (i < kSteps) put(d[x], color, (fade[i] + kBayer[y & 3][x & 3] * 16) >> 8);
    }
  }
}

void Canvas::sprite(const Sprite& s, int x, int y, uint8_t alpha) {
  if (alpha == 0) return;
  const int x0 = std::max(x, 0), x1 = std::min(x + s.w, w_);
  for (int yy = std::max(y, 0); yy < std::min(y + s.h, h_); ++yy) {
    const int from = (yy - y) * s.w - x;
    uint16_t* d = row(yy);
    for (int xx = x0; xx < x1; ++xx) {
      const int a = s.alpha[from + xx];
      if (a && visible(xx, yy)) put(d[xx], s.rgb565[from + xx], strength(a * (alpha + 1) >> 8));
    }
  }
}

void Canvas::mask(const uint8_t* a8, int w, int h, int x, int y, Rgb c, uint8_t alpha) {
  if (alpha == 0) return;
  const uint16_t color = to_565(c);
  const int x0 = std::max(x, 0), x1 = std::min(x + w, w_);
  for (int yy = std::max(y, 0); yy < std::min(y + h, h_); ++yy) {
    const int from = (yy - y) * w - x;
    uint16_t* d = row(yy);
    for (int xx = x0; xx < x1; ++xx) {
      const int a = a8[from + xx];
      if (a && visible(xx, yy)) put(d[xx], color, strength(a * (alpha + 1) >> 8));
    }
  }
}

void Canvas::moon(float cx, float cy, float r, double phase, bool mirrored, Rgb lit,
                  uint8_t dark_alpha) {
  if (dark_alpha) circle(cx, cy, r, rgb(0xffffff), dark_alpha);
  const uint16_t color = to_565(lit);
  const float edge = std::cos(float(phase) * 6.2831853f);  // -1 full, 0 half, 1 new
  const bool light_on_right = (phase < 0.5) != mirrored;
  const int y0 = std::max(px_floor(cy - r), 0), y1 = std::min(px_floor(cy + r) + 1, h_);
  for (int y = y0; y < y1; ++y) {
    const float dy = y + 0.5f - cy, rest = r * r - dy * dy;
    if (rest <= 0) continue;
    const float half = std::sqrt(rest);
    const float a = light_on_right ? cx + edge * half : cx - half;
    const float b = light_on_right ? cx + half : cx - edge * half;
    uint16_t* d = row(y);
    for (int x = std::max(px_floor(a), 0); x < std::min(px_floor(b) + 1, w_); ++x) {
      if (!visible(x, y)) continue;
      const float cover = std::min(float(x + 1), b) - std::max(float(x), a);
      put(d[x], color, int(std::clamp(cover, 0.f, 1.f) * 32 + 0.5f));
    }
  }
}

void Canvas::vertical_tint(int y0, int y1, Rgb c,
                           std::initializer_list<std::pair<float, float>> alpha) {
  const uint16_t color = to_565(c);
  const auto* s = alpha.begin();
  for (int y = std::max(y0, 0); y < std::min(y1, h_); ++y) {
    const float t = float(y - y0) / float(std::max(y1 - y0 - 1, 1));
    while (s + 2 < alpha.end() && t > s[1].first) ++s;
    const float f = std::clamp((t - s[0].first) / (s[1].first - s[0].first), 0.f, 1.f);
    const int strength = int((s[0].second + (s[1].second - s[0].second) * f) * 32 * 16);
    int a[4];
    for (int i = 0; i < 4; ++i) a[i] = (strength + kBayer[y & 3][i]) >> 4;
    if (!(a[0] | a[1] | a[2] | a[3])) continue;
    uint16_t* d = row(y);
    for (int x = 0; x < w_; ++x)
      if (visible(x, y)) put(d[x], color, a[x & 3]);
  }
}
