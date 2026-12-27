#include <doctest/doctest.h>

#include <cmath>
#include <cstdlib>
#include <vector>

#include "mixer.h"
#include "sounds.h"

TEST_CASE("every sound has a loop that fits") {
  size_t total = 0;
  CHECK(sound_clip(Sound::None).size == 0);
  for (Sound s : {Sound::Birds, Sound::Crickets, Sound::Cozy, Sound::Fireplace, Sound::Rain, Sound::Thunder}) {
    CAPTURE(int(s));
    const Clip c = sound_clip(s);
    REQUIRE(c.size > 4);
    total += c.size;
    const int samples = int(c.size - 4) * 2;
    CHECK(samples >= 15 * kSampleRate);
    CHECK(samples <= 45 * kSampleRate);

    Mixer m(sound_clip);
    m.set_volume(5);
    m.play({s, 1});
    std::vector<int16_t> v(size_t(3 * kSampleRate + 2 * samples));
    m.render(v.data(), v.size());
    double power = 0;
    int step = 0, joint = 0;
    for (size_t i = size_t(3 * kSampleRate); i < v.size(); ++i) {
      power += double(v[i]) * v[i];
      const int d = std::abs(v[i] - v[i - 1]);
      step = std::max(step, d);
      if (i % size_t(samples) < 2) joint = std::max(joint, d);
    }
    const double level = std::sqrt(power / (2 * samples));
    CHECK(level > 1200);  // a crackling fire is mostly silence between loud moments
    CHECK(level < 4600);
    CHECK(joint <= step / 2);
  }
  CHECK(total <= 2000000);
}
