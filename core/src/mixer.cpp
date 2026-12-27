#include "mixer.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr size_t kHeader = 4;
constexpr float kFadeStep = 1.f / (3 * kSampleRate), kVolumeStep = 1.f / (.05f * kSampleRate);
constexpr int16_t kSteps[89] = {
    7,    8,    9,    10,   11,   12,   13,   14,   16,   17,   19,   21,   23,    25,    28,    31,    34,    37,
    41,   45,   50,   55,   60,   66,   73,   80,   88,   97,   107,  118,  130,   143,   157,   173,   190,   209,
    230,  253,  279,  307,  337,  371,  408,  449,  494,  544,  598,  658,  724,   796,   876,   963,   1060,  1166,
    1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026,  4428,  4871,  5358,  5894,  6484,
    7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
constexpr int8_t kMoves[8] = {-1, -1, -1, -1, 2, 4, 6, 8};

float toward(float now, float target, float step) {
  return now < target ? std::min(now + step, target) : std::max(now - step, target);
}

}  // namespace

void Mixer::Voice::start(Sound s, Clip c) {
  sound = s;
  clip = c;
  at = (clip.size - kHeader) * 2;  // the end, so that next() reads the header first
}

int Mixer::Voice::next() {
  if (at >= (clip.size - kHeader) * 2) {
    at = 0;
    value = int16_t(clip.data[0] | clip.data[1] << 8);
    index = std::min<int>(clip.data[2], 88);
  }
  const int code = clip.data[kHeader + at / 2] >> (at % 2 * 4) & 15;
  ++at;
  const int step = kSteps[index];
  int change = step >> 3;
  if (code & 4) change += step;
  if (code & 2) change += step >> 1;
  if (code & 1) change += step >> 2;
  value = std::clamp(value + (code & 8 ? -change : change), -32768, 32767);
  index = std::clamp(index + kMoves[code & 7], 0, 88);
  return value;
}

void Mixer::play(SoundChoice c) {
  wanted_ = clip_of_(c.sound).size > kHeader ? c : SoundChoice{Sound::None, 0};
  aim();
}

// Points each voice at the loudness it must reach. A third sound waits until one voice is silent.
void Mixer::aim() {
  for (Voice& v : voices_) v.target = 0;
  if (wanted_.sound == Sound::None) return;
  for (Voice& v : voices_)
    if (v.sound == wanted_.sound) {
      v.target = wanted_.level;
      return;
    }
  for (Voice& v : voices_)
    if (v.gain == 0) {
      v.start(wanted_.sound, clip_of_(wanted_.sound));
      v.target = wanted_.level;
      return;
    }
}

void Mixer::set_volume(int level) { volume_target_ = std::ldexp(1.f, std::clamp(level, 1, 5) - 5); }

bool Mixer::silent() const {
  return wanted_.sound == Sound::None && voices_[0].gain == 0 && voices_[1].gain == 0;
}

void Mixer::render(int16_t* out, size_t count) {
  aim();
  for (size_t i = 0; i < count; ++i) {
    float sum = 0;
    for (Voice& v : voices_) {
      v.gain = toward(v.gain, v.target, kFadeStep);
      if (v.gain > 0) sum += float(v.next()) * v.gain;
    }
    volume_ = toward(volume_, volume_target_, kVolumeStep);
    out[i] = int16_t(std::clamp(sum * volume_, -32768.f, 32767.f));
  }
}
