#include <doctest/doctest.h>

#include <cmath>

#include "turn.h"

namespace {
struct Device {
  Turn turn;
  uint32_t ms = 1000;
  int now = 0;
  // Holds the device for some time. `angle` is where gravity points: 0 is the lower edge, 90 the
  // right edge. `lean` is 0 for an upright screen and 90 for one that lies on its back.
  int hold(float angle, float lean, uint32_t for_ms, float strength = 1) {
    const float a = angle * 0.0174533f, l = lean * 0.0174533f;
    for (uint32_t t = 0; t < for_ms; t += 100, ms += 100)
      now = turn.update(strength * std::cos(l) * std::sin(a), strength * std::cos(l) * std::cos(a),
                        strength * std::sin(l), ms);
    return now;
  }
};
}  // namespace

TEST_CASE("turn: every edge can be the bottom") {
  Device d;
  CHECK(d.hold(0, 10, 1000) == 0);
  CHECK(d.hold(90, 10, 1000) == 1);
  CHECK(d.hold(180, 10, 1000) == 2);
  CHECK(d.hold(-90, 10, 1000) == 3);
  CHECK(d.hold(0, 60, 1000) == 0);  // leans far back on a stand
}

TEST_CASE("turn: the first picture is upright at once") {
  Device d;
  CHECK(d.hold(-90, 20, 100) == 3);
}

TEST_CASE("turn: flat on the table keeps the last direction") {
  Device d;
  d.hold(90, 10, 1000);
  CHECK(d.hold(0, 85, 3000) == 1);
  Device unknown;
  CHECK(unknown.hold(180, 88, 1000) == 0);
}

TEST_CASE("turn: waits until the new position is steady") {
  Device d;
  d.hold(0, 10, 1000);
  CHECK(d.hold(90, 10, 400) == 0);
  CHECK(d.hold(0, 10, 200) == 0);
  CHECK(d.hold(90, 10, 400) == 0);  // the time starts again
  CHECK(d.hold(90, 10, 400) == 1);
}

TEST_CASE("turn: does not flip back and forth near a corner") {
  Device d;
  d.hold(0, 10, 1000);
  CHECK(d.hold(50, 10, 2000) == 0);
  CHECK(d.hold(65, 10, 2000) == 1);
  CHECK(d.hold(40, 10, 2000) == 1);
  CHECK(d.hold(25, 10, 2000) == 0);
}

TEST_CASE("turn: shaking and falling change nothing") {
  Device d;
  d.hold(0, 10, 1000);
  CHECK(d.hold(90, 0, 2000, 1.8f) == 0);
  CHECK(d.hold(90, 0, 2000, .3f) == 0);
}
