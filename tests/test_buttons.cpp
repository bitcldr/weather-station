#include <doctest/doctest.h>

#include <vector>

#include "buttons.h"

namespace {
struct Finger {
  Button b;
  uint32_t ms = 0;
  std::vector<std::pair<uint32_t, Press>> got;  // time since the start of the last hold() call
  void hold(bool down, uint32_t length) {
    got.clear();
    for (uint32_t t = 0; t < length; t += 10, ms += 10)
      if (const Press p = b.update(down, ms); p != Press::None) got.push_back({t, p});
  }
};
}  // namespace

TEST_CASE("a short press counts once, when the button comes up") {
  Finger f;
  f.hold(false, 100);
  f.hold(true, 100);
  CHECK(f.got.empty());
  f.hold(false, 1000);
  REQUIRE(f.got.size() == 1);
  CHECK(f.got[0].second == Press::Short);
  CHECK(f.got[0].first <= 40);
}

TEST_CASE("electrical noise is not a press") {
  Finger f;
  f.hold(false, 100);
  f.hold(true, 20);
  CHECK(f.got.empty());
  f.hold(false, 500);
  CHECK(f.got.empty());
}

TEST_CASE("a hold repeats every half second and is not a short press") {
  Finger f;
  f.hold(false, 100);
  f.hold(true, 1800);
  REQUIRE(f.got.size() == 3);
  for (size_t i = 0; i < 3; ++i) {
    CHECK(f.got[i].second == Press::Hold);
    CHECK(f.got[i].first >= 700 + 500 * i);
    CHECK(f.got[i].first <= 740 + 500 * i);
  }
  f.hold(false, 500);
  CHECK(f.got.empty());
}

TEST_CASE("a button that is down at the start means nothing until it comes up") {
  Finger f;
  f.hold(true, 3000);
  CHECK(f.got.empty());
  f.hold(false, 100);
  CHECK(f.got.empty());
  f.hold(true, 100);
  f.hold(false, 100);
  CHECK(f.got.size() == 1);
}
