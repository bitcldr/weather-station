// Shows the home screen with a sample forecast and prints the frame rate.
#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "display.h"
#include "forecast.h"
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
  forecast.current = {now, 23, 12, 20, w};
}

void draw(lv_timer_t*) {
  const int64_t t = esp_timer_get_time();
  ui->update(state, start + t / 1000000, uint32_t(t / 1000));
  device::frame_rendered(float(esp_timer_get_time() - t) / 1000);
}

}  // namespace

extern "C" void app_main() {
  fill_forecast(start, Weather::Clear);
  device::display_start();
  device::display_brightness(60);
  {
    device::DisplayLock lock;
    ui = new Ui(lv_screen_active());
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
