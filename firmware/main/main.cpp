// Shows all screens with a sample forecast and prints the frame rate.
#include <esp_app_desc.h>
#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "display.h"
#include "forecast.h"
#include "motion.h"
#include "policy.h"
#include "power.h"
#include "turn.h"
#include "ui.h"

namespace {

constexpr int kSecondsPerScene = CONFIG_SPEED_TEST_SECONDS;
constexpr int64_t kMorning = 1782031200;  // 2026-06-21 08:40 UTC
const char* const kNames[] = {"clear", "cloudy", "fog", "rain", "snow", "storm"};

Forecast forecast;
AppState state{{"London", 51.5, -0.12, false, true, 80}, &forecast, true, Link::Online, false, 100};
int64_t start = kMorning;
Ui* ui;

void fill_forecast(int64_t now, Weather w) {
  constexpr float kTemps[] = {19, 20, 21, 22, 23.4f, 24, 25, 26, 26, 25, 24, 23, 22, 20, 19, 18};
  forecast.fetched_at = now;
  forecast.utc_offset_s = 3600;
  forecast.hour_count = 48;
  for (int i = 0; i < 48; ++i)
    forecast.hours[i] = {now / 3600 * 3600 + (i - 3) * 3600LL, kTemps[i % 16], 12, 20, w};
  forecast.day_count = 7;
  for (int i = 0; i < 7; ++i)
    forecast.days[i] = {now / 86400 * 86400 + i * 86400LL, float(21 + i % 4), float(11 + i % 3), 20,
                        Weather((int(w) + i) % 6)};
  forecast.current = {now, 23, 12, 20, w};
}

void draw(lv_timer_t*) {
  const int64_t t = esp_timer_get_time();
  static int64_t next_power = 0;
  if (t >= next_power) {
    const device::Power p = device::power_read();
    if (p.on_battery != state.on_battery) ESP_LOGI("power", "on battery %d, %d percent", p.on_battery, p.pct);
    state.on_battery = p.on_battery;
    state.battery_pct = p.pct;
    next_power = t + 2000000;
  }
  const int64_t utc = start + t / 1000000;
  ui->update(state, utc, uint32_t(t / 1000));
  // The screen stays dark for the one frame in which half of the picture is still turned the old way.
  static Turn turn;
  static int turned = 0;
  static int64_t next_turn = 0;
  bool dark = false;
  if (t >= next_turn) {
    next_turn = t + 100000;
    const auto g = device::gravity_read();
    const int quarters = g ? turn.update(g->x, g->y, g->z, uint32_t(t / 1000)) : turned;
    // A finger on the screen would jump to another place, so the turn waits for it.
    if (quarters != turned && ui->ms_since_touch() > 300) {
      turned = quarters;
      dark = true;
      ESP_LOGI("turn", "%d quarter turns, gravity %.2f %.2f %.2f", turned, g->x, g->y, g->z);
    }
  }
  static int shown = -1;
  const int minute = int((utc + forecast.utc_offset_s) % 86400 / 60);
  const int now = dark ? 0 : brightness_now(minute, ui->ms_since_touch(), state.settings.brightness);
  if (now != shown) device::display_brightness(shown = now);
  if (dark) device::display_turn(turned);
  device::frame_rendered(float(esp_timer_get_time() - t) / 1000);
}

}  // namespace

extern "C" void app_main() {
  fill_forecast(start, Weather::Clear);
  device::display_start();
  {
    device::DisplayLock lock;
    state.version = esp_app_get_description()->version;
    state.settings.brightness = 60;
    ui = new Ui(lv_screen_active(), {[](uint8_t v) { state.settings.brightness = v; },
                                     [] { ESP_LOGI("ui", "setup starts"); }});
    lv_timer_create(draw, 5, nullptr);  // as fast as possible
  }
  for (int i = 0;; i = (i + 1) % 12) {
    const bool night = i >= 6;
    {
      device::DisplayLock lock;
      start = kMorning + (night ? 15 * 3600 : 0);
      fill_forecast(start + esp_timer_get_time() / 1000000, Weather(i % 6));
    }
    vTaskDelay(pdMS_TO_TICKS(3000));  // let the fade finish
    device::frame_stats();
    vTaskDelay(pdMS_TO_TICKS(kSecondsPerScene * 1000));
    const device::FrameStats s = device::frame_stats();
    ESP_LOGI("speed", "%-6s %-5s %5.1f fps  update %5.1f ms  refresh %5.1f ms  free psram %u  free ram %u",
             kNames[i % 6], night ? "night" : "day", s.fps, s.render_ms, s.flush_ms,
             unsigned(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)),
             unsigned(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)));
  }
}
