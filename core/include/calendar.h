#pragma once
#include <cstdint>

struct DateTime {
  int year, month, day, hour, minute, second;  // month and day start at 1
};
DateTime to_date_time(int64_t t);
int64_t from_date_time(const DateTime& d);
