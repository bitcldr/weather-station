#include "hill.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr float kMinRange = 6;            // degrees, so that 1 degree is not a mountain
constexpr float kPadEnd = 112, kBlend = 60;  // level ground for the house
}  // namespace

Hill Hill::build(const Forecast* f, int64_t now) {
  Hill hill;
  hill.y_.fill((kTop + kBottom) / 2);
  if (!f || !forecast_at(*f, now)) return hill;

  const int64_t first = f->hours[0].t, last = f->hours[f->hour_count - 1].t;
  std::array<float, kSamples> temp;
  for (int i = 0; i < kSamples; ++i)
    temp[i] = forecast_at(*f, std::clamp(now + (i + kFirstHour) * int64_t{3600}, first, last))->temp_c;
  const auto [lo, hi] = std::minmax_element(temp.begin(), temp.end());
  const float range = std::max(*hi - *lo, kMinRange);
  const float base = (*hi + *lo - range) / 2;
  for (int i = 0; i < kSamples; ++i)
    hill.y_[i] = kBottom - (temp[i] - base) / range * (kBottom - kTop);
  return hill;
}

float Hill::at_hour(float h) const {
  const float p = std::clamp(h - kFirstHour, 0.f, float(kSamples - 1));
  const int i = std::min(int(p), kSamples - 2);
  const float f = p - i;
  // Monotone cubic: rounded hills that never rise above the real values.
  const auto step = [&](int k) { return y_[k + 1] - y_[k]; };
  const auto slope = [&](int k) {
    if (k == 0) return step(0);
    if (k == kSamples - 1) return step(k - 1);
    const float a = step(k - 1), b = step(k);
    return a * b > 0 ? 2 * a * b / (a + b) : 0.f;
  };
  const float m0 = slope(i), m1 = slope(i + 1), d = step(i);
  return y_[i] + f * (m0 + f * (3 * d - 2 * m0 - m1 + f * (m0 + m1 - 2 * d)));
}

float Hill::y(float x) const {
  const float m = std::clamp((x - kPadEnd) / kBlend, 0.f, 1.f);
  const float level = y_[-kFirstHour];
  return level + (at_hour((x - kNowX) / kPxPerHour) - level) * m * m * (3 - 2 * m);
}

bool Hill::differs(const Hill& other, float pixels) const {
  for (int i = 0; i < kSamples; ++i)
    if (std::fabs(y_[i] - other.y_[i]) > pixels) return true;
  return false;
}
