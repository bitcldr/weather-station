#include <doctest/doctest.h>

#include <algorithm>

#include "golden.h"
#include "policy.h"
#include "ui_fixture.h"

namespace {
bool overlap(const lv_area_t& a, const lv_area_t& b) {
  return a.x1 <= b.x2 && b.x1 <= a.x2 && a.y1 <= b.y2 && b.y1 <= a.y2;
}
int differing(const std::vector<uint16_t>& a, const std::vector<uint16_t>& b, int x0, int y0, int x1, int y1) {
  int n = 0;
  for (int y = y0; y < y1; ++y)
    for (int x = x0; x < x1; ++x) n += a[size_t(y * 480 + x)] != b[size_t(y * 480 + x)];
  return n;
}
}  // namespace

TEST_CASE("home: time, temperature and three later hours") {
  const Forecast f = sample_forecast(kSummerMorning);
  TestScreen t;
  t.show(sample_state(&f), kSummerMorning);
  CHECK(t.label("09:40"));
  CHECK(t.label("23°"));
  CHECK(t.label("Now"));
  // 12:40 is nearer to 13:00. The value belongs to the hour that the label names.
  CHECK(t.label("13:00"));
  CHECK(t.label("16:00"));
  CHECK(t.label("19:00"));
  CHECK(t.label("26°"));
}

TEST_CASE("home: long temperatures stay clear of the clock and the edges") {
  struct { float c; bool f; const char* text; } cases[] = {
      {-40, false, "\u221240°"}, {40, true, "104°"}, {-75.6f, true, "\u2212104°"}};
  for (const auto& k : cases)
    for (bool h24 : {true, false}) {
      CAPTURE(k.text);
      CAPTURE(h24);
      const int64_t late = kSummerMorning + 13 * 3600 + 18 * 60;  // 22:58, a wide time
      Forecast f = sample_forecast(late);
      f.current.temp_c = k.c;
      AppState s = sample_state(&f);
      s.settings.fahrenheit = k.f;
      s.settings.clock_24h = h24;
      TestScreen t;
      t.show(s, late);
      const auto* temp = t.label(k.text);
      const auto* clock = t.label(h24 ? "22:58" : "10:58 PM");
      REQUIRE(temp);
      REQUIRE(clock);
      CHECK(area_of(temp).x1 >= 24);
      CHECK(area_of(temp).x2 <= 456);
      CHECK(area_of(clock).x2 <= 456);
      CHECK_FALSE(overlap(area_of(temp), area_of(clock)));
    }
}

TEST_CASE("home: hour labels stand at their places") {
  const int64_t now = kSummerMorning - 20 * 60;  // 09:20, so the labels are 12, 3 and 6
  const Forecast f = sample_forecast(now);
  AppState s = sample_state(&f);
  s.settings.clock_24h = false;
  TestScreen t;
  t.show(s, now);
  const Point shift = text_shift(now);
  struct { const char* text; int x; } want[] = {{"Now", 62}, {"12 PM", 179}, {"3 PM", 296}, {"6 PM", 413}};
  for (const auto& w : want) {
    CAPTURE(w.text);
    const auto* label = t.label(w.text);
    REQUIRE(label);
    const lv_area_t a = area_of(label);
    CHECK(std::abs((a.x1 + a.x2) / 2 - w.x - int(shift.x)) <= 1);
    CHECK(a.x1 >= 8);
    CHECK(a.x2 <= 471);
    CHECK(a.y2 <= 471);
  }
}

TEST_CASE("home: without a usable forecast the sky and clock go on") {
  Forecast ended = sample_forecast(kSummerMorning, Weather::Rain, 20);
  const int64_t later = ended.hours[19].t + 3600;
  for (const Forecast* f : {static_cast<const Forecast*>(nullptr), static_cast<const Forecast*>(&ended)}) {
    CAPTURE((f != nullptr));
    AppState s = sample_state(f);
    s.link = Link::Offline;
    TestScreen t;
    t.show(s, later);
    CHECK(t.label("--"));
    CHECK(t.label("No connection"));
    CHECK_FALSE(t.label("Now"));
    // A flat hill: grass and not sky just below its level, over the whole width.
    CHECK(t.px[size_t(356 * 480 + 200)] == t.px[size_t(356 * 480 + 204)]);
    CHECK(t.px[size_t(356 * 480 + 200)] == t.px[size_t(356 * 480 + 460)]);
  }
}

TEST_CASE("home: the message fits the state of the connection") {
  AppState s = sample_state(nullptr);
  TestScreen t;
  s.link = Link::Connecting;
  t.show(s, kSummerMorning);
  CHECK(t.label("Connecting"));
  s.link = Link::Online;  // the same second, so a state change alone must update the screen
  t.show(s, kSummerMorning);
  CHECK(t.label("Getting the forecast"));
}

TEST_CASE("home: an old forecast shows its age") {
  const Forecast f = sample_forecast(kSummerMorning);
  AppState s = sample_state(&f);
  TestScreen t;
  t.show(s, kSummerMorning);
  CHECK_FALSE(t.label("Updated 5 h ago"));
  t.show(s, kSummerMorning + 5 * 3600);
  CHECK(t.label("Updated 5 h ago"));
  CHECK_FALSE(t.label("--"));
  CHECK_FALSE(t.label("No connection"));
}

TEST_CASE("home: without a valid time there is no sky") {
  const Forecast f = sample_forecast(kSummerMorning);
  AppState s = sample_state(&f);
  s.time_valid = false;
  TestScreen t;
  t.show(s, 0);
  CHECK(t.label("Getting the time"));
  CHECK_FALSE(t.label("Now"));
  std::vector<uint16_t> corner(t.px.begin(), t.px.begin() + 480 * 100);
  CHECK(std::count(corner.begin(), corner.end(), corner[0]) == 480 * 100);
  s.time_valid = true;
  t.show(s, kSummerMorning);
  CHECK_FALSE(t.label("Getting the time"));
  CHECK(t.label("23°"));
}

TEST_CASE("home: the battery shows only on battery power") {
  const Forecast f = sample_forecast(kSummerMorning);
  AppState s = sample_state(&f);
  TestScreen t;
  t.show(s, kSummerMorning);
  const auto usb = t.px;
  s.on_battery = true;
  t.show(s, kSummerMorning);
  const auto battery = t.px;
  CHECK(differing(usb, battery, 390, 74, 460, 112) > 150);
  CHECK(differing(usb, battery, 0, 112, 480, 480) == 0);
  s.battery_pct = 20;
  t.show(s, kSummerMorning);
  CHECK(differing(battery, t.px, 390, 74, 460, 112) > 60);
  s.on_battery = false;
  t.show(s, kSummerMorning);
  CHECK(t.px == usb);
}

TEST_CASE("home: a weather change fades for two seconds") {
  const Forecast clear = sample_forecast(kSummerMorning), snow = sample_forecast(kSummerMorning, Weather::Snow);
  const size_t hillside = 440 * 480 + 240;
  TestScreen t;
  t.show(sample_state(&clear), kSummerMorning, 10000);
  const uint16_t before = t.px[hillside];
  const auto blue = [&] { return from_565(t.px[hillside]).b; };
  const int start = blue();
  t.show(sample_state(&snow), kSummerMorning + 1, 10040);
  CHECK(t.px[hillside] == before);
  t.show(sample_state(&snow), kSummerMorning + 2, 11040);
  const int middle = blue();
  t.show(sample_state(&snow), kSummerMorning + 3, 12040);
  const int end = blue();
  CHECK(start < middle);
  CHECK(middle < end);
  t.show(sample_state(&snow), kSummerMorning + 4, 13000);
  CHECK(blue() == end);
}

TEST_CASE("home: golden pictures") {
  struct { const char* name; int64_t now; Weather w; bool us, forecast; } shots[] = {
      {"home_clear_morning", kSummerMorning, Weather::Clear, false, true},
      {"home_cloudy_noon_us", kSummerMorning + 3 * 3600, Weather::Cloudy, true, true},
      {"home_rain_night", kSummerMorning + 15 * 3600, Weather::Rain, false, true},
      {"home_offline_evening", kSummerMorning + 11 * 3600, Weather::Clear, false, false}};
  for (const auto& k : shots) {
    CAPTURE(k.name);
    const Forecast f = sample_forecast(k.now, k.w);
    AppState s = sample_state(k.forecast ? &f : nullptr);
    s.settings.fahrenheit = k.us;
    s.settings.clock_24h = !k.us;
    s.on_battery = k.us;
    if (!k.forecast) s.link = Link::Offline;
    TestScreen t;
    t.show(s, k.now);
    CHECK(golden_difference(k.name, t.px.data()) < 1.5);
  }
}

// The scene writes into the strip at once, but LVGL may fill a background later, from a second
// thread. A background that is queued behind the scene then wipes out part of the sky.
TEST_CASE("home: nothing is painted behind the scene") {
  const Forecast f = sample_forecast(kSummerMorning);
  TestScreen t;
  lv_obj_t* screen = lv_display_get_screen_active(t.display);
  int painted = 0;
  const auto count = [](lv_event_t* e) { ++*static_cast<int*>(lv_event_get_user_data(e)); };
  lv_obj_add_event_cb(screen, count, LV_EVENT_DRAW_MAIN, &painted);
  lv_obj_add_event_cb(lv_obj_get_child(screen, 0), count, LV_EVENT_DRAW_MAIN, &painted);
  t.show(sample_state(&f), kSummerMorning);
  CHECK(painted == 0);

  AppState waiting = sample_state(&f);
  waiting.time_valid = false;  // without the scene, the plain background is needed
  t.show(waiting, kSummerMorning);
  CHECK(painted > 0);
}
