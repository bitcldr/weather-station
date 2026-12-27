#include "day_player.h"

#include <algorithm>

namespace {
constexpr int64_t kDay = 86400;
}

void DayPlayer::start(int64_t utc, int64_t last_hour, uint32_t ms) {
  from_ = utc;
  to_ = std::min(utc + kDay, last_hour);
  start_ = ms;
  playing_ = to_ > from_;
}

int64_t DayPlayer::shown(int64_t utc, uint32_t ms) {
  if (!playing_) return utc;
  const int64_t t = from_ + int64_t(uint32_t(ms - start_)) * kDay / kPlayMs;
  if (t < to_) return t;
  playing_ = false;
  return utc;
}
