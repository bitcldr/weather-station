#include <doctest/doctest.h>

#include "policy.h"
#include "soundscape.h"

namespace {
constexpr int64_t kMin = 60000;
void check(Weather w, bool day, Sound sound, float level) {
  CAPTURE(int(w));
  CAPTURE(day);
  const SoundChoice c = sound_for(w, day);
  CHECK(c.sound == sound);
  CHECK(c.level == doctest::Approx(level));
}
}  // namespace

TEST_CASE("each weather has its sound") {
  for (Weather w : {Weather::Clear, Weather::Cloudy}) {
    check(w, true, Sound::Birds, 1);
    check(w, false, Sound::Crickets, .5f);
  }
  for (bool day : {true, false}) {
    check(Weather::Overcast, day, Sound::Cozy, 1);
    check(Weather::Fog, day, Sound::Cozy, 1);
    check(Weather::Rain, day, Sound::Rain, 1);
    check(Weather::Storm, day, Sound::Thunder, 1);
    check(Weather::Snow, day, Sound::Fireplace, 1);
  }
}

TEST_CASE("night is from 22:00 to 07:00") {
  CHECK_FALSE(is_night(21 * 60 + 59));
  CHECK(is_night(22 * 60));
  CHECK(is_night(0));
  CHECK(is_night(6 * 60 + 59));
  CHECK_FALSE(is_night(7 * 60));
}

TEST_CASE("sound is off at first, and a press switches it") {
  SoundSwitch s({});
  CHECK_FALSE(s.playing(0, false));
  s.toggle(0, false);
  CHECK(s.playing(0, false));
  CHECK(s.settings().on);
  s.toggle(1, false);
  CHECK_FALSE(s.playing(1, false));
  CHECK_FALSE(s.settings().on);
}

TEST_CASE("sound stops at 22:00 and returns at 07:00") {
  SoundSwitch s({true, 3});
  CHECK(s.playing(0, false));
  CHECK_FALSE(s.playing(1, true));
  CHECK(s.playing(540 * kMin, false));
}

TEST_CASE("a night press plays for 30 minutes and keeps the day setting") {
  SoundSwitch s({true, 3});
  CHECK_FALSE(s.playing(0, true));
  s.toggle(0, true);
  CHECK(s.playing(29 * kMin, true));
  CHECK_FALSE(s.playing(30 * kMin, true));
  CHECK(s.settings().on);
  CHECK(s.playing(600 * kMin, false));  // the morning after
}

TEST_CASE("a second night press stops the sound") {
  SoundSwitch s({false, 3});
  s.toggle(0, true);
  s.toggle(1000, true);
  CHECK_FALSE(s.playing(1001, true));
  CHECK_FALSE(s.playing(600 * kMin, false));
}

TEST_CASE("a night sound that runs past 07:00 ends after its 30 minutes") {
  SoundSwitch s({false, 3});
  s.toggle(0, true);
  CHECK(s.playing(20 * kMin, false));
  CHECK_FALSE(s.playing(30 * kMin, false));
}

TEST_CASE("a press after 07:00 stops a night sound that still runs") {
  SoundSwitch s({true, 3});
  s.toggle(0, true);
  s.toggle(10 * kMin, false);
  CHECK_FALSE(s.playing(10 * kMin, false));
  CHECK_FALSE(s.settings().on);
}

TEST_CASE("the volume has five steps and starts again") {
  SoundSwitch s({true, 3});
  for (int want : {4, 5, 1, 2, 3}) {
    s.next_volume();
    CHECK(s.settings().volume == want);
  }
}

TEST_CASE("damaged settings give a usable volume") {
  CHECK(SoundSwitch({true, 0}).settings().volume == 1);
  CHECK(SoundSwitch({true, 200}).settings().volume == 5);
}
