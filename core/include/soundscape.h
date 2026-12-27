#pragma once
#include <cstdint>

#include "forecast.h"

enum class Sound : uint8_t { None, Birds, Crickets, Cozy, Fireplace, Rain, Thunder };

struct SoundChoice {
  Sound sound;
  float level;  // 0..1
};
SoundChoice sound_for(Weather w, bool is_day);

struct SoundSettings {
  bool on = false;
  uint8_t volume = 3;  // 1 to 5
};

// Decides whether sound plays. `ms` is a clock that never jumps, `night` is is_night() of now.
class SoundSwitch {
 public:
  explicit SoundSwitch(SoundSettings s);
  // At night, a press gives 30 minutes of sound and does not change the setting for the day.
  void toggle(int64_t ms, bool night);
  void next_volume();  // starts again after the loudest
  bool playing(int64_t ms, bool night) const;
  SoundSettings settings() const { return s_; }

 private:
  SoundSettings s_;
  int64_t night_until_ = INT64_MIN;
};
