#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

#include "adpcm_encoder.h"
#include "mixer.h"

namespace {

constexpr int kFade = 3 * kSampleRate;

std::vector<int16_t> tone(int hz, int amplitude, int length) {
  std::vector<int16_t> v(static_cast<size_t>(length));
  for (int i = 0; i < length; ++i) v[size_t(i)] = int16_t(amplitude * std::sin(6.283185307 * hz * i / kSampleRate));
  return v;
}

// One second each, so whole periods fit and the loop is perfect.
Clip test_clip(Sound s) {
  static const auto low = encode_loop(tone(200, 12000, kSampleRate)), middle = encode_loop(tone(440, 12000, kSampleRate)),
                    high = encode_loop(tone(1000, 12000, kSampleRate)), loud = encode_loop(tone(200, 32000, kSampleRate));
  switch (s) {
    case Sound::Birds: return {low.data(), low.size()};
    case Sound::Wind: return {middle.data(), middle.size()};
    case Sound::Rain: return {high.data(), high.size()};
    case Sound::Thunder: return {loud.data(), loud.size()};
    default: return {nullptr, 0};
  }
}

// How much of one tone is in the samples, as an amplitude.
double part(const std::vector<int16_t>& v, int hz) {
  double s = 0, c = 0;
  for (size_t i = 0; i < v.size(); ++i) {
    s += v[i] * std::sin(6.283185307 * hz * double(i) / kSampleRate);
    c += v[i] * std::cos(6.283185307 * hz * double(i) / kSampleRate);
  }
  return 2 * std::hypot(s, c) / double(v.size());
}

struct Player {
  Mixer m{test_clip};
  Player() { m.set_volume(5); }
  std::vector<int16_t> run(int samples) {
    std::vector<int16_t> v(static_cast<size_t>(samples));
    for (size_t i = 0; i < v.size(); i += 512) m.render(&v[i], std::min<size_t>(512, v.size() - i));
    return v;
  }
};

int biggest_step(const std::vector<int16_t>& v) {
  int n = 0;
  for (size_t i = 1; i < v.size(); ++i) n = std::max(n, std::abs(v[i] - v[i - 1]));
  return n;
}

}  // namespace

TEST_CASE("mixer: silent before the first sound") {
  Player p;
  CHECK(p.m.silent());
  for (int16_t v : p.run(1000)) CHECK(v == 0);
}

TEST_CASE("mixer: a clip comes out as it went in and loops without a step") {
  Player p;
  p.m.play({Sound::Wind, 1});
  p.run(kFade);
  CHECK_FALSE(p.m.silent());
  const auto v = p.run(3 * kSampleRate);
  const auto want = tone(440, 12000, 3 * kSampleRate);
  double worst = 0;
  for (size_t i = 0; i < v.size(); ++i) worst = std::max(worst, std::fabs(double(v[i]) - want[i]));
  CHECK(worst < .03 * 32768);
}

TEST_CASE("mixer: a change of sound fades over three seconds") {
  Player p;
  p.m.play({Sound::Birds, 1});
  p.run(kFade);
  p.m.play({Sound::Rain, 1});
  p.run(kFade / 2 - kSampleRate / 20);
  const auto middle = p.run(kSampleRate / 10);
  CHECK(part(middle, 200) > 2000);
  CHECK(part(middle, 1000) > 2000);
  p.run(kFade / 2);
  const auto end = p.run(kSampleRate);
  CHECK(part(end, 200) < 60);
  CHECK(part(end, 1000) > 11500);
}

TEST_CASE("mixer: many quick changes give no click and end with the last sound") {
  Player p;
  p.m.play({Sound::Birds, 1});
  p.run(kSampleRate / 2);
  p.m.play({Sound::Rain, 1});
  auto all = p.run(kSampleRate / 2);
  p.m.play({Sound::None, 0});
  p.m.play({Sound::Wind, 1});
  const auto rest = p.run(3 * kFade);
  all.insert(all.end(), rest.begin(), rest.end());
  // A 1000 Hz tone moves up to 3420 per sample, a 200 Hz tone up to 684.
  CHECK(biggest_step(all) < 4200);
  const auto end = p.run(kSampleRate);
  CHECK(part(end, 440) > 11500);
  CHECK(part(end, 1000) < 60);
}

TEST_CASE("mixer: the same sound again changes nothing, and a new level fades") {
  Player p;
  p.m.play({Sound::Wind, 1});
  p.run(kFade);
  p.m.play({Sound::Wind, 1});
  CHECK(part(p.run(kSampleRate), 440) > 11500);
  p.m.play({Sound::Wind, .35f});
  p.run(kFade);
  CHECK(part(p.run(kSampleRate), 440) == doctest::Approx(4200).epsilon(.05));
}

TEST_CASE("mixer: off ends in complete silence") {
  Player p;
  p.m.play({Sound::Rain, 1});
  p.run(kFade);
  p.m.play({Sound::None, 0});
  p.run(kFade + 512);
  CHECK(p.m.silent());
  for (int16_t v : p.run(2000)) CHECK(v == 0);
}

TEST_CASE("mixer: a sound without a clip is silence") {
  Player p;
  p.m.play({Sound::Crickets, 1});
  p.run(kFade + 512);
  for (int16_t v : p.run(2000)) CHECK(v == 0);
}

TEST_CASE("mixer: two loud sounds do not overflow") {
  Player p;
  p.m.play({Sound::Thunder, 1});
  p.run(kFade);
  p.m.play({Sound::Birds, 1});
  // An overflow would jump by about 65000.
  CHECK(biggest_step(p.run(kFade)) < 4000);
}

TEST_CASE("mixer: five volume steps of 6 dB without a click") {
  Player p;
  p.m.play({Sound::Wind, 1});
  p.run(kFade);
  double before = part(p.run(kSampleRate), 440);
  for (int level = 4; level >= 1; --level) {
    p.m.set_volume(level);
    // The tone itself moves up to 1503 per sample, and the coding adds some noise.
    CHECK(biggest_step(p.run(kSampleRate / 20 + 512)) < 1900);
    const double now = part(p.run(kSampleRate), 440);
    CHECK(before / now == doctest::Approx(2).epsilon(.04));
    before = now;
  }
}
