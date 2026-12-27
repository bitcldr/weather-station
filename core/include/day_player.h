#pragma once
#include <cstdint>

constexpr uint32_t kPlayMs = 15000;  // for 24 hours

// Turns the time since a button press into the time that the screen shows.
class DayPlayer {
 public:
  // Plays from `utc` to 24 hours later, or to `last_hour` if that comes first.
  void start(int64_t utc, int64_t last_hour, uint32_t ms);
  void stop() { playing_ = false; }
  bool playing() const { return playing_; }
  int64_t shown(int64_t utc, uint32_t ms);  // `utc` itself when nothing plays

 private:
  bool playing_ = false;
  int64_t from_ = 0, to_ = 0;
  uint32_t start_ = 0;
};
