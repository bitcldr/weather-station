#include <doctest/doctest.h>

#include <cmath>
#include <set>
#include <utility>

#include "policy.h"

namespace {
constexpr int64_t kMidnight = 1766534400;  // 2025-12-24 00:00 UTC
constexpr uint32_t kLongAgo = 3600 * 1000;
constexpr int clock_minute(int h, int m) { return h * 60 + m; }
}  // namespace

TEST_CASE("failed requests wait longer each time, up to the normal interval") {
  CHECK(refresh_delay_s(0) == 900);
  CHECK(refresh_delay_s(1) == 60);
  CHECK(refresh_delay_s(2) == 120);
  CHECK(refresh_delay_s(3) == 240);
  CHECK(refresh_delay_s(4) == 480);
  CHECK(refresh_delay_s(5) == 900);
  CHECK(refresh_delay_s(100) == 900);
}

TEST_CASE("the screen dims at night until someone touches it") {
  CHECK(brightness_now(clock_minute(21, 59), kLongAgo, 80) == 80);
  CHECK(brightness_now(clock_minute(22, 0), kLongAgo, 80) == 10);
  CHECK(brightness_now(clock_minute(0, 0), kLongAgo, 80) == 10);
  CHECK(brightness_now(clock_minute(6, 59), kLongAgo, 80) == 10);
  CHECK(brightness_now(clock_minute(7, 0), kLongAgo, 80) == 80);
  CHECK(brightness_now(clock_minute(23, 0), 14900, 80) == 80);
  CHECK(brightness_now(clock_minute(23, 0), 15100, 80) == 10);
  CHECK(brightness_now(clock_minute(23, 0), kLongAgo, 5) == 5);
}

TEST_CASE("the animation runs at half speed on battery") {
  CHECK(frame_interval_ms(false) == 5);  // no wait, because the drawing itself takes about 35 ms
  CHECK(frame_interval_ms(true) == 66);
}

TEST_CASE("text shifts slowly around its place") {
  for (int64_t hour = 0; hour < 48; ++hour) {
    std::set<std::pair<float, float>> seen;
    for (int slot = 0; slot < 20; ++slot) {
      const int64_t start = kMidnight + hour * 3600 + slot * 180;
      const Point p = text_shift(start), last = text_shift(start + 179), next = text_shift(start + 180);
      CHECK((p.x == last.x && p.y == last.y));
      CHECK(std::abs(p.x) <= 2);
      CHECK(std::abs(p.y) <= 2);
      CHECK(std::abs(p.x - next.x) + std::abs(p.y - next.y) == 1);  // a bigger step is visible
      seen.insert({p.x, p.y});
    }
    CHECK(seen.size() >= 9);
  }
}

TEST_CASE("an old forecast tells its age") {
  const auto age = [](int64_t s) { return age_label(kMidnight, kMidnight + s); };
  CHECK(age(-3600) == "");  // the clock was corrected backwards
  CHECK(age(0) == "");
  CHECK(age(2 * 3600 - 60) == "");
  CHECK(age(2 * 3600) == "Updated 2 h ago");
  CHECK(age(23 * 3600 + 3599) == "Updated 23 h ago");
  CHECK(age(26 * 3600) == "Updated 1 day ago");
  CHECK(age(50 * 3600) == "Updated 2 days ago");
}

TEST_CASE("temperatures") {
  CHECK(format_temp(-0.4f, false) == "0°");
  CHECK(format_temp(-4, false) == "\u22124°");
  CHECK(format_temp(21.6f, false) == "22°");
  CHECK(format_temp(40, true) == "104°");
  CHECK(format_temp(-17.8f, true) == "0°");
  CHECK(format_temp(-40, true) == "\u221240°");
}

TEST_CASE("clock times") {
  CHECK(format_time(kMidnight, 0, true) == "00:00");
  CHECK(format_time(kMidnight, 0, false) == "12:00 AM");
  CHECK(format_time(kMidnight + 12 * 3600, 0, false) == "12:00 PM");
  CHECK(format_time(kMidnight + 9 * 3600 + 5 * 60, 0, true) == "09:05");
  CHECK(format_time(kMidnight + 9 * 3600 + 5 * 60, 0, false) == "9:05 AM");
  CHECK(format_time(kMidnight, 19800, true) == "05:30");
  CHECK(format_time(kMidnight, -5 * 3600, false) == "7:00 PM");
  CHECK(format_time(0, -3600, true) == "23:00");  // before 1970, as with an unset clock
  CHECK(format_hour(kMidnight + 15 * 3600, 0, true) == "15:00");
  constexpr int64_t kSunday = 1782031200;  // 2026-06-21 08:40 UTC
  CHECK(format_date(kSunday, 0) == "Sun 21 Jun");
  CHECK(format_date(kSunday + 15 * 3600, 3600) == "Mon 22 Jun");  // 23:40 UTC is already the next day
  CHECK(format_date(kSunday, -9 * 3600) == "Sat 20 Jun");
  CHECK(format_date(0, -3600) == "Wed 31 Dec");  // before 1970, as with an unset clock
  CHECK(format_hour(kMidnight + 15 * 3600, 0, false) == "3 PM");
  CHECK(format_hour(kMidnight, 0, false) == "12 AM");
}
