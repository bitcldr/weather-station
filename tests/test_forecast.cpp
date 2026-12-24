#include <doctest/doctest.h>

#include <cstring>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>

#include "forecast.h"

static const int64_t kStart = 1798070400;

static std::string read_file(const std::string& path) {
  std::ifstream in(path);
  std::stringstream s;
  s << in.rdbuf();
  return s.str();
}

static std::string list(int n, const std::function<std::string(int)>& item) {
  std::string s = "[";
  for (int i = 0; i < n; ++i) s += (i ? "," : "") + item(i);
  return s + "]";
}

struct JsonOptions {
  int null_temp_from = 1000;
  int null_rain_at = -1;
  int temp_count_delta = 0;
};

// Hour i has temperature i and weather code 3 up to hour 3, then 61.
static std::string make_json(int hours, JsonOptions o = {}) {
  auto num = [](auto v) { return std::to_string(v); };
  return "{\"utc_offset_seconds\":3600,\"current\":{\"time\":" + num(kStart + 7200) +
         ",\"temperature_2m\":50.5,\"weather_code\":95,\"wind_speed_10m\":9},\"hourly\":{\"time\":" +
         list(hours, [&](int i) { return num(kStart + i * 3600LL); }) + ",\"temperature_2m\":" +
         list(hours + o.temp_count_delta,
              [&](int i) { return i >= o.null_temp_from ? std::string("null") : num(i); }) +
         ",\"weather_code\":" + list(hours, [&](int i) { return num(i <= 3 ? 3 : 61); }) +
         ",\"precipitation_probability\":" +
         list(hours, [&](int i) { return i == o.null_rain_at ? std::string("null") : num(40); }) +
         ",\"wind_speed_10m\":" + list(hours, [&](int i) { return num(i * 2); }) +
         "},\"daily\":{\"time\":" + list(7, [&](int i) { return num(kStart + i * 86400LL); }) +
         ",\"weather_code\":[0,1,2,3,45,61,95],\"temperature_2m_max\":[1,2,3,4,5,6,7]," +
         "\"temperature_2m_min\":[-1,-2,-3,-4,-5,-6,-7],\"precipitation_probability_max\":[0,1,2,3,4,5,null]}}";
}

TEST_CASE("real reply") {
  Forecast f{};
  REQUIRE(parse_forecast(read_file(TEST_DIR "/data/forecast.json"), 1798089400, f));
  CHECK(f.hour_count == 168);
  CHECK(f.day_count == 7);
  CHECK(f.fetched_at == 1798089400);
  CHECK(f.current.temp_c == doctest::Approx(11.0));
  CHECK(f.current.weather == Weather::Overcast);
  CHECK(f.days[0].hi_c == doctest::Approx(13.2));
  CHECK(f.days[0].weather == Weather::Rain);
}

TEST_CASE("clock change gives 167 or 169 hours") {
  for (int n : {167, 169}) {
    Forecast f{};
    REQUIRE(parse_forecast(make_json(n), 1, f));
    CHECK(f.hour_count == n);
    CHECK(f.utc_offset_s == 3600);
  }
}

TEST_CASE("more hours than the storage holds are cut") {
  Forecast f{};
  REQUIRE(parse_forecast(make_json(200), 1, f));
  CHECK(f.hour_count == 170);
}

TEST_CASE("weather codes") {
  auto all = [](std::initializer_list<int> codes, Weather w) {
    for (int c : codes) {
      CAPTURE(c);
      CHECK(weather_from_wmo(c) == w);
    }
  };
  all({0, 1}, Weather::Clear);
  all({2, 42, -5, 1000}, Weather::Cloudy);
  all({3}, Weather::Overcast);
  all({45, 48}, Weather::Fog);
  all({51, 61, 67, 80, 82}, Weather::Rain);
  all({71, 77, 85, 86}, Weather::Snow);
  all({95, 99}, Weather::Storm);
}

TEST_CASE("damaged replies leave the old forecast unchanged") {
  Forecast f{};
  REQUIRE(parse_forecast(make_json(168), 77, f));
  const Forecast before = f;
  const std::string real = read_file(TEST_DIR "/data/forecast.json");
  for (const std::string& bad :
       {std::string(), std::string("{}"), std::string("[1,2]"), real.substr(0, real.size() / 2),
        make_json(168, {1000, -1, -3}), make_json(168, {0, -1, 0}),
        std::string("{\"error\":true,\"reason\":\"limit\"}")}) {
    CHECK_FALSE(parse_forecast(bad, 99, f));
    CHECK(f.fetched_at == before.fetched_at);
    CHECK(f.hour_count == before.hour_count);
    CHECK(f.hours[10].temp_c == before.hours[10].temp_c);
  }
}

TEST_CASE("null at the end shortens the forecast") {
  Forecast f{};
  REQUIRE(parse_forecast(make_json(168, {100, -1, 0}), 1, f));
  CHECK(f.hour_count == 100);
}

TEST_CASE("null rain chance becomes 0") {
  Forecast f{};
  REQUIRE(parse_forecast(make_json(168, {1000, 5, 0}), 1, f));
  CHECK(f.hours[4].rain_pct == 40);
  CHECK(f.hours[5].rain_pct == 0);
  CHECK(f.days[6].rain_pct == 0);
}

TEST_CASE("values between hours") {
  Forecast f{};
  REQUIRE(parse_forecast(make_json(168), 1, f));
  auto h = forecast_at(f, kStart + 3 * 3600 + 1800);
  REQUIRE(h);
  CHECK(h->temp_c == doctest::Approx(3.5));
  CHECK(h->wind_kmh == doctest::Approx(7));
  CHECK(h->weather == Weather::Overcast);
  REQUIRE(forecast_at(f, kStart));
  CHECK(forecast_at(f, kStart)->temp_c == doctest::Approx(0));
}

TEST_CASE("outside the range there is no value") {
  Forecast f{};
  REQUIRE(parse_forecast(make_json(168), 1, f));
  CHECK_FALSE(forecast_at(f, kStart - 1));
  CHECK(forecast_at(f, kStart + 167 * 3600));
  CHECK_FALSE(forecast_at(f, kStart + 167 * 3600 + 1));
  CHECK_FALSE(forecast_at(Forecast{}, kStart));
}

TEST_CASE("current reading counts for one hour") {
  Forecast f{};
  REQUIRE(parse_forecast(make_json(168), 1, f));
  const int64_t t = f.current.t;
  CHECK(forecast_now(f, t + 59 * 60)->temp_c == doctest::Approx(50.5));
  CHECK(forecast_now(f, t + 59 * 60)->weather == Weather::Storm);
  CHECK(forecast_now(f, t + 61 * 60)->temp_c == doctest::Approx(2 + 61 / 60.0));
}

TEST_CASE("forecast: request address") {
  const std::string url = forecast_url(51.50735, -0.12776);
  CHECK(url.rfind("https://api.open-meteo.com/v1/forecast?latitude=51.51&longitude=-0.13&current=", 0) == 0);
  for (const char* part : {"&hourly=temperature_2m,weather_code,precipitation_probability,wind_speed_10m",
                           "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max",
                           "&forecast_days=7", "&timezone=auto", "&timeformat=unixtime"})
    CHECK(url.find(part) != std::string::npos);
  CHECK(forecast_url(-90, 180).find("latitude=-90.00&longitude=180.00&") != std::string::npos);
}
