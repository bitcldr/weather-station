#include "turn.h"

#include <cmath>

namespace {
constexpr float kFlat = .35f;      // with less gravity along the screen, it lies on a table
constexpr float kClear = 1.7f;     // the new edge must be this much lower: 60 degrees, not 45
constexpr uint32_t kSteadyMs = 600;
}  // namespace

int Turn::update(float x, float y, float z, uint32_t ms) {
  const float ax = std::fabs(x), ay = std::fabs(y), total = std::sqrt(x * x + y * y + z * z);
  const bool moving = total < .8f || total > 1.2f;
  const bool sideways = ax > ay;
  const float most = sideways ? ax : ay, least = sideways ? ay : ax;
  int edge = now_;
  if (!moving && most > kFlat && most > kClear * least) edge = sideways ? (x > 0 ? 1 : 3) : (y > 0 ? 0 : 2);
  if (edge != wanted_) {
    wanted_ = edge;
    since_ = ms;
  }
  // The first clear reading counts at once, or the device would start with a turned picture.
  const bool clear = !moving && most > kFlat;
  if (wanted_ != now_ && (!known_ || ms - since_ >= kSteadyMs)) now_ = wanted_;
  known_ = known_ || clear;
  return now_;
}
