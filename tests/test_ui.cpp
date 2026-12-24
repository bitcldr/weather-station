#include <doctest/doctest.h>

#include <algorithm>
#include <cstring>

#include "golden.h"
#include "hill.h"
#include "policy.h"
#include "ui_fixture.h"

LV_FONT_DECLARE(font_urbanist_26)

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

TEST_CASE("home: the hours stand on a light bar with room around them") {
  const int64_t night = kSummerMorning + 15 * 3600;
  Forecast f = sample_forecast(night);
  for (Hour& h : f.hours) h.temp_c = -20;
  for (int i = 0; i < 6; ++i) f.hours[size_t(i)].temp_c = 0;  // the hill falls to its lowest point
  AppState s = sample_state(&f);
  s.settings.clock_24h = false;  // the widest hours
  TestScreen t;
  t.show(s, night);
  const Point shift = text_shift(night);
  const auto green = [&](int x, int y) { return from_565(t.px[size_t((y + int(shift.y)) * 480 + x + int(shift.x))]).g; };
  int top = 435, bottom = 435;
  while (top > 0 && green(120, top - 1) > green(120, 475) + 12) --top;  // between two labels
  while (bottom < 479 && green(120, bottom + 1) > green(120, 475) + 12) ++bottom;
  CHECK(bottom - top + 1 >= 46);
  CHECK(bottom - top + 1 <= 52);
  // 26 px letters are 19 px high and stand on the baseline.
  const lv_area_t now = area_of(t.label("Now")), last = area_of(t.label("10 AM"));
  const int baseline = now.y1 - int(shift.y) + lv_font_get_line_height(&font_urbanist_26) - font_urbanist_26.base_line;
  CHECK(baseline <= 446);
  CHECK(std::abs((baseline - 19 - top) - (bottom + 1 - baseline)) <= 2);
  CHECK(green(now.x1 - int(shift.x) - 20, 435) > green(120, 475) + 12);
  CHECK(green(last.x2 - int(shift.x) + 20, 435) > green(120, 475) + 12);
  // The lowest temperature stands on its baseline 38 px below the hill.
  const Hill hill = Hill::build(&f, night);
  CHECK(hill.y(413) == doctest::Approx(Hill::kBottom).epsilon(0.01));
  CHECK(hill.y(413) + 38 + 6 <= top);
}

TEST_CASE("home: no bar without hours") {
  AppState s = sample_state(nullptr);
  TestScreen t;
  t.show(s, kSummerMorning);
  const auto green = [&](int y) { return from_565(t.px[size_t(y * 480 + 40)]).g; };
  CHECK(std::abs(green(435) - green(475)) < 20);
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

namespace {
struct Touched {  // a home screen that was not touched for 20 seconds
  Forecast f;
  AppState s;
  int64_t now;
  TestScreen t;
  explicit Touched(int64_t at = kSummerMorning, int hours = 168)
      : f(sample_forecast(at, Weather::Cloudy, hours)), s(sample_state(&f)), now(at) {
    t.wait(s, now, 20000);
  }
  void tap(int x, int y) { t.tap(s, now, x, y); }
  void swipe(lv_point_t a, lv_point_t b) { t.swipe(s, now, a, b); }
  void open(Screen screen) {
    t.ui->show(screen);
    t.wait(s, now, 1000);
  }
};
}  // namespace

TEST_CASE("touch: the sky and the hill open their details") {
  Touched d;
  CHECK(d.t.ui->screen() == Screen::Home);
  d.tap(240, 150);
  CHECK(d.t.ui->screen() == Screen::SunMoon);
  CHECK(d.t.label("Sunrise 04:43"));
  CHECK_FALSE(d.t.label("23°"));  // the home text makes room
  d.tap(240, 150);
  CHECK(d.t.ui->screen() == Screen::Home);
  CHECK(d.t.label("23°"));
  CHECK(d.t.count("Sunrise") == 0);
  const float hill = Hill::build(&d.f, d.now).y(240);
  d.tap(240, int(hill) + 30);
  CHECK(d.t.ui->screen() == Screen::Hourly);
}

TEST_CASE("touch: swipe up for the week and down for home") {
  Touched d;
  d.swipe({240, 400}, {240, 200});
  CHECK(d.t.ui->screen() == Screen::Week);
  d.swipe({240, 200}, {240, 400});
  CHECK(d.t.ui->screen() == Screen::Home);
  d.swipe({100, 200}, {380, 210});  // sideways means nothing here
  CHECK(d.t.ui->screen() == Screen::Home);
}

TEST_CASE("touch: hold for three seconds opens the settings") {
  Touched d;
  d.t.press(d.s, d.now, 240, 150, 2500);
  CHECK(d.t.ui->screen() == Screen::Home);
  d.t.press(d.s, d.now, 240, 150, 600);
  CHECK(d.t.ui->screen() == Screen::Settings);
  d.t.release(d.s, d.now);
  CHECK(d.t.ui->screen() == Screen::Settings);
  d.t.press(d.s, d.now, 240, 440, 3500);  // a second hold does nothing and is no tap
  d.t.release(d.s, d.now);
  CHECK(d.t.ui->screen() == Screen::Settings);
  d.tap(240, 30);
  CHECK(d.t.ui->screen() == Screen::Home);
}

TEST_CASE("touch: a hold also works when no touch events arrive in between") {
  Touched d;
  d.t.press(d.s, d.now, 240, 150, 40);
  for (int i = 0; i < 160; ++i) {
    lv_tick_inc(20);
    d.t.ui->update(d.s, d.now, 50000 + uint32_t(i) * 20);
  }
  CHECK(d.t.ui->screen() == Screen::Settings);
}

TEST_CASE("touch: details close after 30 seconds without a touch") {
  Touched d;
  d.tap(240, 150);
  d.t.wait(d.s, d.now, 29000);
  CHECK(d.t.ui->screen() == Screen::SunMoon);
  d.swipe({100, 200}, {380, 210});
  CHECK(d.t.ui->ms_since_touch() < 200);
  d.t.wait(d.s, d.now, 29000);
  CHECK(d.t.ui->screen() == Screen::SunMoon);
  d.t.wait(d.s, d.now, 1100);
  CHECK(d.t.ui->screen() == Screen::Home);
}

TEST_CASE("touch: a screen that the program opens also stays for 30 seconds") {
  Touched d;
  d.t.wait(d.s, d.now, 20000);
  d.open(Screen::Week);
  CHECK(d.t.ui->screen() == Screen::Week);
}

TEST_CASE("touch: the first touch on a dimmed screen only wakes it") {
  Touched d(kSummerMorning + 13 * 3600 + 20 * 60);  // 23:00
  d.tap(240, 150);
  CHECK(d.t.ui->screen() == Screen::Home);
  CHECK(d.t.ui->ms_since_touch() < 200);
  d.tap(240, 150);
  CHECK(d.t.ui->screen() == Screen::SunMoon);
}

TEST_CASE("details: only settings open while the time is unknown") {
  Touched d;
  d.s.time_valid = false;
  d.t.wait(d.s, 0, 100);
  d.t.tap(d.s, 0, 240, 150);
  d.t.swipe(d.s, 0, {240, 400}, {240, 200});
  CHECK(d.t.ui->screen() == Screen::Home);
  d.t.press(d.s, 0, 240, 150, 3200);
  d.t.release(d.s, 0);
  CHECK(d.t.ui->screen() == Screen::Settings);
  CHECK(d.t.label("Settings"));
  CHECK_FALSE(d.t.label("Getting the time"));
}

TEST_CASE("details: hourly shows 24 hours, or what is left") {
  Touched d;
  d.open(Screen::Hourly);
  CHECK(d.t.label("09:00"));
  CHECK(d.t.count(":00") == 24);
  CHECK(d.t.count("20%") == 24);
  const int before = area_of(d.t.label("13:00")).x1;
  d.swipe({400, 240}, {210, 240});
  CHECK(d.t.ui->screen() == Screen::Hourly);
  d.t.wait(d.s, d.now, 1000);
  REQUIRE(d.t.label("13:00"));
  CHECK(area_of(d.t.label("13:00")).x1 < before - 100);

  Touched few(kSummerMorning, 8);  // the list starts three hours ago
  few.open(Screen::Hourly);
  CHECK(few.t.count(":00") == 5);
}

TEST_CASE("details: closing a list that still glides is safe") {
  Touched d;
  d.open(Screen::Hourly);
  for (int x = 460; x > 60; x -= 100) d.t.press(d.s, d.now, x, 240, 20);
  d.t.pressed = false;
  d.t.wait(d.s, d.now, 20);
  d.t.ui->show(Screen::Home);
  for (uint32_t ms = 50000; ms < 51000; ms += 100) {
    d.t.wait(d.s, d.now, 100);
    d.t.show(d.s, d.now, ms);
  }
  CHECK(d.t.label("23°"));
}

TEST_CASE("details: wind and temperature follow the unit") {
  Touched d;
  d.f.hours[3].wind_kmh = 16.1f;
  d.open(Screen::Hourly);
  CHECK(d.t.label("16"));
  CHECK(d.t.label("Wind km/h"));
  d.s.settings.fahrenheit = true;
  d.t.wait(d.s, d.now, 40);
  CHECK(d.t.label("10"));
  CHECK(d.t.label("Wind mph"));
  CHECK(d.t.label("72°"));
}

TEST_CASE("details: week shows the days that are left") {
  Touched d;
  d.open(Screen::Week);
  for (const char* name : {"Today", "Monday", "Saturday"}) CHECK(d.t.label(name));
  CHECK(d.t.label("26°"));
  CHECK(d.t.label("16°"));
  d.f.day_count = 3;
  d.f.fetched_at += 1;
  d.t.wait(d.s, d.now, 40);
  CHECK(d.t.count("day") == 3);
  d.now += 86400;  // no new forecast since yesterday
  d.t.wait(d.s, d.now, 40);
  CHECK(d.t.count("day") == 2);
  CHECK(d.t.label("Today"));
  CHECK_FALSE(d.t.label("Monday"));
}

TEST_CASE("details: a message replaces a missing forecast") {
  for (Screen screen : {Screen::Hourly, Screen::Week}) {
    Touched d;
    d.s.forecast = nullptr;
    d.open(screen);
    CHECK(d.t.label("No forecast yet. It appears after the device connects."));
  }
}

TEST_CASE("details: sun and moon at a pole") {
  Touched d(1798113600);  // 2026-12-24 12:00 UTC
  d.s.settings.lat = 69.65, d.s.settings.lon = 18.96;
  d.open(Screen::SunMoon);
  CHECK(d.t.label("The sun does not rise today"));
  CHECK(d.t.label("Full moon"));
  CHECK(d.t.count("Illumination") == 1);
  CHECK(d.t.count("Next full moon 24 Dec") + d.t.count("Next full moon 22 Jan") == 1);
  d.now = kSummerMorning;
  d.t.wait(d.s, d.now, 40);
  CHECK(d.t.label("The sun does not set today"));
}

TEST_CASE("settings: brightness, setup and device facts") {
  Touched d;
  d.open(Screen::Settings);
  CHECK(d.t.label("London"));
  CHECK(d.t.label("Connected"));
  CHECK(d.t.label("Version 1.2.3"));
  CHECK(d.t.label("Weather data by Open-Meteo.com"));
  CHECK(d.t.label("80%"));
  CHECK(d.t.brightness.empty());
  d.swipe({350, 172}, {150, 172});
  REQUIRE_FALSE(d.t.brightness.empty());
  CHECK(d.t.brightness.back() >= 10);
  CHECK(d.t.brightness.back() < 60);
  d.swipe({350, 172}, {5, 172});
  CHECK(d.t.brightness.back() == 10);
  CHECK(d.t.label("10%"));
  CHECK(d.t.ui->screen() == Screen::Settings);

  d.tap(240, 250);
  CHECK(d.t.setups == 0);
  CHECK(d.t.label("Tap again to confirm"));
  d.tap(240, 250);
  CHECK(d.t.setups == 1);
}

static const lv_obj_t* find_label(const lv_obj_t* o, const std::string& text) {
  if (lv_obj_check_type(o, &lv_label_class) && text == lv_label_get_text(o)) return o;
  for (uint32_t i = 0; i < lv_obj_get_child_count(o); ++i)
    if (const lv_obj_t* found = find_label(lv_obj_get_child(o, int32_t(i)), text)) return found;
  return nullptr;
}

TEST_CASE("settings: a new connection state stays in its place") {
  Touched d;
  const auto top = [&](const char* text) {
    const lv_obj_t* label = find_label(lv_display_get_screen_active(d.t.display), text);
    REQUIRE(label);
    lv_area_t a;
    lv_obj_get_coords(label, &a);
    return a.y1;
  };
  d.open(Screen::Settings);
  const int link = top("Connected"), city = top("London");
  d.s.link = Link::Offline;
  std::strcpy(d.s.settings.city, "Oslo");
  d.t.wait(d.s, d.now, 40);
  CHECK(top("No connection") == link);
  CHECK(top("Oslo") == city);
}

TEST_CASE("home: no clock before the time zone is known") {
  AppState s = sample_state(nullptr);
  TestScreen t;
  t.show(s, kSummerMorning);
  CHECK(t.label("--"));
  CHECK_FALSE(t.label(format_time(kSummerMorning, 0, true)));
}

TEST_CASE("settings: letters of European city names") {
  for (uint32_t letter : {0xFCu, 0xF8u, 0xE3u, 0xC5u, 0xDFu, 0xF3u, 0x17Au, 0x159u, 0x130u, 0x15Fu, 0x219u}) {
    CAPTURE(letter);
    lv_font_glyph_dsc_t g;
    CHECK(lv_font_get_glyph_dsc(&font_urbanist_26, &g, letter, 0));
    CHECK_FALSE(g.is_placeholder);
  }
}

TEST_CASE("settings: letters that the font does not have become plain") {
  Touched d;
  std::strcpy(d.s.settings.city, "Łódź, Đakovo, Ħamrun, Cēsis, Kuldīgas ģ");
  d.open(Screen::Settings);
  CHECK(d.t.label("Lódź, Dakovo, Hamrun, Cēsis, Kuldīgas g"));
  std::strcpy(d.s.settings.city, "Wrocław");
  d.t.wait(d.s, d.now, 40);
  CHECK(d.t.label("Wroclaw"));
}

TEST_CASE("setup: shows the way into the temporary network") {
  Touched d(kSummerMorning + 13 * 3600 + 20 * 60);  // 23:00, when the screen would dim
  d.s.setup = {"Weather-1A2B", "k7m2p9x4qa", false};
  for (bool time_valid : {false, true}) {
    CAPTURE(time_valid);
    d.s.time_valid = time_valid;
    d.open(Screen::Setup);
    CHECK(d.t.label("Scan with your phone"));
    CHECK(d.t.label("Weather-1A2B"));
    CHECK(d.t.label("k7m2p9x4qa"));
    CHECK_FALSE(d.t.label("Getting the time"));
    d.tap(240, 240);
    d.swipe({240, 200}, {240, 400});
    d.t.wait(d.s, d.now, 40000);
    CHECK(d.t.ui->screen() == Screen::Setup);  // only the program ends the setup
    CHECK(d.t.ui->ms_since_touch() < 100);     // a dark code cannot be scanned
    d.s.setup.phone_connected = true;
    d.t.wait(d.s, d.now, 40);
    CHECK(d.t.label("Continue on your phone"));
    CHECK(d.t.label("192.168.4.1"));
    CHECK_FALSE(d.t.label("Scan with your phone"));
    d.s.setup.phone_connected = false;
  }
}

TEST_CASE("setup: golden pictures") {
  for (bool phone : {false, true}) {
    AppState s = sample_state(nullptr);
    s.time_valid = false;
    s.setup = {"Weather-1A2B", "k7m2p9x4qa", phone};
    TestScreen t;
    t.ui->show(Screen::Setup);
    t.show(s, 0, 20000);
    t.show(s, 0, 21000);
    CHECK(golden_difference(phone ? "setup_phone" : "setup_scan", t.px.data()) < 1.5);
  }
}

TEST_CASE("details: golden pictures") {
  struct { const char* name; Screen screen; int64_t now; Weather w; bool us; } shots[] = {
      {"detail_sun_moon", Screen::SunMoon, kSummerMorning + 3 * 86400, Weather::Clear, false},
      {"detail_hourly", Screen::Hourly, kSummerMorning, Weather::Rain, false},
      {"detail_hourly_us", Screen::Hourly, kSummerMorning + 14 * 3600, Weather::Clear, true},
      {"detail_week", Screen::Week, kSummerMorning, Weather::Cloudy, false},
      {"detail_settings", Screen::Settings, kSummerMorning, Weather::Snow, false}};
  for (const auto& k : shots) {
    CAPTURE(k.name);
    Forecast f = sample_forecast(k.now, k.w);
    constexpr Weather kMix[] = {Weather::Clear, Weather::Cloudy, Weather::Rain, Weather::Storm, Weather::Snow, Weather::Fog};
    for (int i = 0; i < 7; ++i) f.days[size_t(i)].weather = kMix[i % 6];
    AppState s = sample_state(&f);
    s.settings.fahrenheit = k.us;
    s.settings.clock_24h = !k.us;
    TestScreen t;
    t.ui->show(k.screen);
    t.show(s, k.now, 20000);
    t.show(s, k.now, 21000);
    CHECK(golden_difference(k.name, t.px.data()) < 1.5);
  }
}
