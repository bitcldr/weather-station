#include "calendar.h"

namespace {
constexpr int64_t kDay = 86400;
constexpr int64_t kEra = 146097;  // days in 400 years
// Years start on 1 March here. A leap day then comes last, and one formula gives all months.
constexpr int64_t kShift = 719468;  // days from 0000-03-01 to 1970-01-01
int64_t floor_div(int64_t a, int64_t b) { return a / b - (a % b < 0); }
}  // namespace

DateTime to_date_time(int64_t t) {
  const int64_t days = floor_div(t, kDay), rest = t - days * kDay;
  const int64_t era = floor_div(days + kShift, kEra), doe = days + kShift - era * kEra;
  const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const int64_t m = (5 * doy + 2) / 153;
  const int month = int(m < 10 ? m + 3 : m - 9);
  return {int(yoe + era * 400 + (month <= 2)), month, int(doy - (153 * m + 2) / 5 + 1),
          int(rest / 3600), int(rest / 60 % 60), int(rest % 60)};
}

int64_t from_date_time(const DateTime& d) {
  const int64_t y = d.year - (d.month <= 2), era = floor_div(y, 400), yoe = y - era * 400;
  const int64_t doy = (153 * (d.month > 2 ? d.month - 3 : d.month + 9) + 2) / 5 + d.day - 1;
  const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return (era * kEra + doe - kShift) * kDay + d.hour * 3600 + d.minute * 60 + d.second;
}
