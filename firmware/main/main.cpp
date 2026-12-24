// Speed test: shows each scene in turn and prints the frame rate.
#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <cstring>

#include "display.h"
#include "scene_view.h"

namespace {

constexpr int kSecondsPerScene = CONFIG_SPEED_TEST_SECONDS;
const char* const kNames[] = {"clear", "cloudy", "fog", "rain", "snow", "storm"};
int current = 5;
bool day = true;
Scene* scene;
Hill hill;
lv_obj_t* view;

void draw(lv_timer_t*) {
  const int64_t start = esp_timer_get_time();
  const Weather w = Weather(current);
  scene->prepare({{day ? 0.95f : -0.95f, 0.4f, day}, 0.4, false, w, w, 1.f, uint32_t(start / 1000), &hill});
  lv_obj_invalidate(view);
  device::frame_rendered(float(esp_timer_get_time() - start) / 1000);
}

}  // namespace

// Times the parts of one frame without LVGL, into fast internal memory.
void benchmark() {
  constexpr int kRows = 24;
  auto* strip = static_cast<uint16_t*>(heap_caps_aligned_alloc(64, 480 * kRows * 2, MALLOC_CAP_INTERNAL));
  auto* slow = static_cast<uint8_t*>(heap_caps_aligned_alloc(64, 480 * 480 * 2, MALLOC_CAP_SPIRAM));
  const auto time = [](auto&& work) {
    const int64_t t = esp_timer_get_time();
    for (int i = 0; i < 5; ++i) work();
    return float(esp_timer_get_time() - t) / 5000;
  };
  ESP_LOGI("speed", "copy one frame, external to internal: %.1f ms", time([&] {
    for (int y = 0; y < 480; y += kRows) memcpy(strip, slow + y * 960, 960 * kRows);
  }));
  ESP_LOGI("speed", "swap bytes of one frame: %.1f ms", time([&] {
    for (int y = 0; y < 480; y += kRows) lv_draw_sw_rgb565_swap(strip, 480 * kRows);
  }));
  for (int w = 0; w < 6; ++w) {
    const Weather k = Weather(w);
    scene->prepare({{-0.95f, 0.4f, false}, 0.4, false, k, k, 1.f, 9000, &hill});
    ESP_LOGI("speed", "draw %-6s %.1f ms", kNames[w], time([&] {
      for (int y = 0; y < 480; y += kRows) scene->draw(strip, y, kRows);
    }));
  }
  heap_caps_free(strip);
  heap_caps_free(slow);
}

extern "C" void app_main() {
  scene = new Scene();
  hill = Hill::build(nullptr, 0);
  benchmark();
  device::display_start();
  device::display_brightness(60);
  {
    device::DisplayLock lock;
    view = scene_view_create(lv_screen_active(), scene);
    lv_timer_create(draw, 5, nullptr);  // as fast as possible
  }
  for (;; current = (current + 1) % 6, day ^= current == 5) {
    vTaskDelay(pdMS_TO_TICKS(1000));
    device::frame_stats();
    vTaskDelay(pdMS_TO_TICKS(kSecondsPerScene * 1000));
    const device::FrameStats s = device::frame_stats();
    ESP_LOGI("speed", "%-6s %-5s %5.1f fps  prepare %5.1f ms  refresh %5.1f ms  free psram %u  free ram %u",
             kNames[current], day ? "day" : "night", s.fps, s.render_ms, s.flush_ms,
             unsigned(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)),
             unsigned(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)));
  }
}
