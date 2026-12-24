#pragma once
#include <lvgl.h>

#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "forecast.h"
#include "ui.h"

// A screen without a window.
struct TestScreen {
  std::vector<uint16_t> px = std::vector<uint16_t>(480 * 480);
  lv_display_t* display;
  lv_indev_t* touch;
  lv_point_t finger{240, 240};
  bool pressed = false;
  std::vector<int> brightness;  // values that the slider sent
  int setups = 0;
  std::unique_ptr<Ui> ui;

  TestScreen() {
    static const bool started = (lv_init(), true);
    (void)started;
    display = lv_display_create(480, 480);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, px.data(), nullptr, uint32_t(px.size() * 2), LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_flush_cb(display, [](lv_display_t* d, const lv_area_t*, uint8_t*) { lv_display_flush_ready(d); });
    touch = lv_indev_create();
    lv_indev_set_type(touch, LV_INDEV_TYPE_POINTER);
    lv_indev_set_display(touch, display);
    lv_indev_set_mode(touch, LV_INDEV_MODE_EVENT);  // read only when the test says so
    lv_indev_set_user_data(touch, this);
    lv_indev_set_read_cb(touch, [](lv_indev_t* i, lv_indev_data_t* d) {
      const auto* t = static_cast<TestScreen*>(lv_indev_get_user_data(i));
      d->point = t->finger;
      d->state = t->pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    });
    ui = std::make_unique<Ui>(lv_display_get_screen_active(display),
                              UiActions{[this](uint8_t v) { brightness.push_back(v); }, [this] { ++setups; }});
  }
  ~TestScreen() {
    ui.reset();
    lv_anim_delete(touch, nullptr);  // LVGL would let a list glide on with the deleted device
    lv_indev_delete(touch);
    lv_display_delete(display);
  }

  void show(const AppState& s, int64_t utc, uint32_t ms = 20000) {
    ui->update(s, utc, ms);
    lv_obj_invalidate(lv_display_get_screen_active(display));
    lv_refr_now(display);
  }
  // Lets time pass in frames of 20 ms, as on the device.
  void wait(const AppState& s, int64_t utc, uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += 20) {
      lv_tick_inc(20);
      lv_indev_read(touch);
      ui->update(s, utc, 20000 + lv_tick_get());
      lv_obj_update_layout(lv_display_get_screen_active(display));  // drawing would do this
    }
  }
  void press(const AppState& s, int64_t utc, int x, int y, uint32_t ms) {
    finger = {x, y};
    pressed = true;
    wait(s, utc, ms);
  }
  void release(const AppState& s, int64_t utc) {
    pressed = false;
    wait(s, utc, 40);
  }
  void tap(const AppState& s, int64_t utc, int x, int y) {
    press(s, utc, x, y, 80);
    release(s, utc);
  }
  void swipe(const AppState& s, int64_t utc, lv_point_t from, lv_point_t to) {
    for (int i = 0; i <= 8; ++i)
      press(s, utc, from.x + (to.x - from.x) * i / 8, from.y + (to.y - from.y) * i / 8, 20);
    release(s, utc);
  }
  // All labels that contain this text, also those that need scrolling.
  int count(const std::string& part) const { return count(lv_display_get_screen_active(display), part); }
  // The visible label with this text, or null.
  lv_obj_t* label(const std::string& text) const {
    return find(lv_display_get_screen_active(display), text);
  }

 private:
  static int count(lv_obj_t* o, const std::string& part) {
    if (lv_obj_is_hidden(o)) return 0;
    int n = lv_obj_check_type(o, &lv_label_class) && std::string(lv_label_get_text(o)).find(part) != std::string::npos;
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); ++i) n += count(lv_obj_get_child(o, int32_t(i)), part);
    return n;
  }
  static lv_obj_t* find(lv_obj_t* o, const std::string& text) {
    if (lv_obj_check_type(o, &lv_label_class) && lv_obj_is_visible(o) && text == lv_label_get_text(o)) return o;
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); ++i)
      if (auto* found = find(lv_obj_get_child(o, int32_t(i)), text)) return found;
    return nullptr;
  }
};

inline lv_area_t area_of(const lv_obj_t* o) {
  lv_area_t a;
  lv_obj_get_coords(o, &a);
  return a;
}

constexpr int64_t kSummerMorning = 1782031200;  // 2026-06-21 08:40 UTC, 09:40 in London

// Hourly forecast that starts three hours before `now` and has 23 degrees at 09:40 local time.
inline Forecast sample_forecast(int64_t now, Weather weather = Weather::Clear, int hours = 168) {
  Forecast f{};
  f.fetched_at = now;
  f.utc_offset_s = 3600;
  f.hour_count = uint16_t(hours);
  const float temps[] = {19, 20, 21, 22, 23.4f, 24, 25, 26, 26, 25, 24, 23, 22, 20, 19, 18};
  for (int i = 0; i < hours; ++i)
    f.hours[size_t(i)] = {now / 3600 * 3600 + (i - 3) * 3600LL, temps[i % 16], 12, 20, weather};
  f.day_count = 7;
  const int64_t midnight = (now + 3600) / 86400 * 86400 - 3600;
  for (int i = 0; i < 7; ++i)
    f.days[size_t(i)] = {midnight + i * 86400LL, float(20 + i), float(10 + i), 20, weather};
  f.current = {now - 300, 23, 12, 20, weather};
  return f;
}

inline AppState sample_state(const Forecast* f) {
  AppState s{};
  std::strcpy(s.settings.city, "London");
  s.settings.lat = 51.5, s.settings.lon = -0.12;
  s.settings.clock_24h = true;
  s.settings.brightness = 80;
  s.forecast = f;
  s.time_valid = true;
  s.link = Link::Online;
  s.battery_pct = 70;
  s.version = "1.2.3";
  return s;
}
