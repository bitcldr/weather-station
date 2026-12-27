#pragma once
#include <cstddef>
#include <cstdint>

#include "soundscape.h"

constexpr int kSampleRate = 22050;

// A loop in IMA ADPCM, 4 bits per sample, low half first. The first four bytes are the state of
// the decoder at the joint: the value (int16, little endian), the step index, and a zero.
struct Clip {
  const uint8_t* data;
  size_t size;
};

// Plays one sound at a time and fades to the next one in about 3 seconds.
class Mixer {
 public:
  explicit Mixer(Clip (*clip_of)(Sound)) : clip_of_(clip_of) {}
  void play(SoundChoice c);
  void set_volume(int level);  // 1 to 5, 6 dB apart
  void render(int16_t* out, size_t count);
  bool silent() const;  // nothing plays and nothing fades

 private:
  struct Voice {
    Sound sound = Sound::None;
    Clip clip{};
    size_t at = 0;  // in half bytes after the header
    int value = 0, index = 0;
    float gain = 0, target = 0;
    void start(Sound s, Clip c);
    int next();
  };
  void aim();

  Clip (*clip_of_)(Sound);
  SoundChoice wanted_{Sound::None, 0};
  Voice voices_[2];
  float volume_ = .25f, volume_target_ = .25f;
};
