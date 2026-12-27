#include "soundscape.h"

#include <algorithm>

namespace {
constexpr int64_t kNightSoundMs = 30 * 60000;
constexpr uint8_t kLoudest = 5;
}  // namespace

SoundChoice sound_for(Weather w, bool is_day) {
  switch (w) {
    case Weather::Clear:
    case Weather::Cloudy: return {is_day ? Sound::Birds : Sound::Crickets, 1};
    case Weather::Overcast:
    case Weather::Fog: return {Sound::Wind, 1};
    case Weather::Rain: return {Sound::Rain, 1};
    case Weather::Storm: return {Sound::Thunder, 1};
    case Weather::Snow: return {Sound::Wind, .35f};
  }
  return {Sound::None, 0};
}

SoundSwitch::SoundSwitch(SoundSettings s) : s_(s) { s_.volume = std::clamp<uint8_t>(s_.volume, 1, kLoudest); }

bool SoundSwitch::playing(int64_t ms, bool night) const { return (s_.on && !night) || ms < night_until_; }

void SoundSwitch::toggle(int64_t ms, bool night) {
  if (playing(ms, night)) {
    night_until_ = INT64_MIN;
    if (!night) s_.on = false;
  } else if (night) {
    night_until_ = ms + kNightSoundMs;
  } else {
    s_.on = true;
  }
}

void SoundSwitch::next_volume() { s_.volume = uint8_t(s_.volume % kLoudest + 1); }
