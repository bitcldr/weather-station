#pragma once
#include <array>
#include <cstdint>

#include "forecast.h"

// The front hill of the scene. Its height follows the temperature of the next hours.
class Hill {
 public:
  static constexpr float kNowX = 62, kPxPerHour = 39;
  static constexpr float kTop = 308, kBottom = 364;  // leaves room for the temperatures and hours

  static Hill build(const Forecast* f, int64_t now);  // null gives a flat hill
  float y(float x) const;
  bool differs(const Hill& other, float pixels) const;

 private:
  static constexpr int kFirstHour = -1, kSamples = 13;
  float at_hour(float h) const;
  std::array<float, kSamples> y_{};
};
