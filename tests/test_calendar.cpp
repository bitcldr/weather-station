#include <doctest/doctest.h>

#include "calendar.h"

TEST_CASE("calendar: known moments") {
  struct { int64_t t; DateTime d; } cases[] = {{0, {1970, 1, 1, 0, 0, 0}},
                                               {951782400, {2000, 2, 29, 0, 0, 0}},
                                               {1782031200, {2026, 6, 21, 8, 40, 0}},
                                               {1798761599, {2026, 12, 31, 23, 59, 59}},
                                               {1835395200, {2028, 2, 29, 0, 0, 0}},
                                               {4102444799, {2099, 12, 31, 23, 59, 59}}};
  for (const auto& k : cases) {
    CAPTURE(k.t);
    const DateTime d = to_date_time(k.t);
    CHECK(d.year == k.d.year);
    CHECK(d.month == k.d.month);
    CHECK(d.day == k.d.day);
    CHECK(d.hour == k.d.hour);
    CHECK(d.minute == k.d.minute);
    CHECK(d.second == k.d.second);
    CHECK(from_date_time(k.d) == k.t);
  }
}

TEST_CASE("calendar: every day of a century there and back") {
  for (int64_t t = 946684800; t < 4102444800; t += 86400 + 61) CHECK(from_date_time(to_date_time(t)) == t);
}
