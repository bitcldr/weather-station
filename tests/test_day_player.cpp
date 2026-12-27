#include <doctest/doctest.h>

#include "day_player.h"

TEST_CASE("playback runs through 24 hours in 15 seconds and ends") {
  DayPlayer p;
  p.start(1000000, 1000000 + 7 * 86400, 500);
  CHECK(p.playing());
  CHECK(p.shown(1000000, 500) == 1000000);
  CHECK(p.shown(1000007, 500 + 7500) == 1000000 + 43200);
  CHECK(p.shown(1000015, 500 + 15000) == 1000015);
  CHECK_FALSE(p.playing());
}

TEST_CASE("playback keeps its speed and stops at the last hour") {
  DayPlayer p;
  p.start(1000000, 1000000 + 43200, 0);
  CHECK(p.shown(1000003, 3750) == 1000000 + 21600);
  CHECK(p.shown(1000008, 7500) == 1000008);
  CHECK_FALSE(p.playing());
}

TEST_CASE("playback without hours ahead does not start") {
  DayPlayer p;
  p.start(1000000, 1000000, 0);
  CHECK_FALSE(p.playing());
  CHECK(p.shown(1000005, 5000) == 1000005);
}

TEST_CASE("playback stops when asked") {
  DayPlayer p;
  p.start(1000000, 1000000 + 86400, 0);
  p.stop();
  CHECK_FALSE(p.playing());
  CHECK(p.shown(1000003, 3000) == 1000003);
}

TEST_CASE("playback survives the wrap of the millisecond counter") {
  DayPlayer p;
  p.start(1000000, 1000000 + 86400, 0xffffff00u);
  CHECK(p.shown(1000007, 0xffffff00u + 7500u) == 1000000 + 43200);
}
