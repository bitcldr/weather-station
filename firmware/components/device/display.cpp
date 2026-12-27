#include "display.h"

#include <atomic>

#include "esp_err.h"

#include "bsp/display.h"  // needs esp_err.h first
#include "bsp/esp-bsp.h"
#include "bsp/touch.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "scene_view.h"

namespace device {
namespace {

constexpr int kStripRows = 24;  // even, because the panel accepts only even row pairs

std::atomic<uint32_t> frames{0}, render_us{0}, flush_us{0};
esp_lcd_panel_handle_t panel;
esp_lcd_touch_handle_t touch_panel;
int64_t refresh_start = 0, stats_start = 0;

void even_rows(lv_event_t* e) {
  auto* a = static_cast<lv_area_t*>(lv_event_get_param(e));
  if (!a) return;
  a->x1 &= ~1;
  a->y1 &= ~1;
  a->x2 |= 1;
  a->y2 |= 1;
}

void on_refresh(lv_event_t* e) {
  const int64_t now = esp_timer_get_time();
  if (lv_event_get_code(e) == LV_EVENT_REFR_START) {
    refresh_start = now;
  } else {
    flush_us += uint32_t(now - refresh_start);
  }
}

// A task on the network's core, which is idle most of the time, does half of the drawing.
struct Work {
  void (*job)(void*);
  void* data;
} work;
TaskHandle_t helper;
// Not a task notification, because the LVGL adapter sends those to the drawing task as well.
SemaphoreHandle_t work_done;

void help(void*) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    work.job(work.data);
    xSemaphoreGive(work_done);
  }
}

void share(void (*job)(void*), void* a, void* b) {
  work = {job, a};
  xTaskNotifyGive(helper);
  job(b);
  xSemaphoreTake(work_done, portMAX_DELAY);
}

}  // namespace

// Starts the panel as the board package does, with one difference: the strip buffers are in fast
// internal memory. The package puts them in external memory, which is much slower.
lv_display_t* display_start() {
  constexpr int kHelperPriority = 10;  // above the network's requests, below the Wi-Fi driver
  work_done = xSemaphoreCreateBinary();
  if (work_done && xTaskCreatePinnedToCore(help, "draw_help", 4096, nullptr, kHelperPriority, &helper, 0) == pdPASS)
    scene_view_share(share);
  esp_lv_adapter_config_t adapter = ESP_LV_ADAPTER_DEFAULT_CONFIG();
  adapter.task_core_id = 1;
  adapter.task_stack_size = 16 * 1024;
  ESP_ERROR_CHECK(esp_lv_adapter_init(&adapter));

  esp_lcd_panel_io_handle_t io;
  bsp_display_config_t panel_config = {};
  panel_config.max_transfer_sz = BSP_LCD_H_RES * kStripRows * 2;
  ESP_ERROR_CHECK(bsp_display_new(&panel_config, &panel, &io));

  esp_lv_adapter_display_config_t config = {};
  config.panel = panel;
  config.panel_io = io;
  config.profile.interface = ESP_LV_ADAPTER_PANEL_IF_OTHER;
  config.profile.rotation = ESP_LV_ADAPTER_ROTATE_0;
  config.profile.hor_res = BSP_LCD_H_RES;
  config.profile.ver_res = BSP_LCD_V_RES;
  config.profile.buffer_height = kStripRows;
  config.profile.use_psram = false;
  config.profile.require_double_buffer = true;
  config.tear_avoid_mode = ESP_LV_ADAPTER_TEAR_AVOID_MODE_NONE;
  lv_display_t* d = esp_lv_adapter_register_display(&config);
  if (!d) return nullptr;

  bsp_display_cfg_t touch = {};
  touch.touch_flags.swap_xy = 1;
  touch.touch_flags.mirror_y = 1;
  ESP_ERROR_CHECK(bsp_touch_new(&touch, &touch_panel));
  const esp_lv_adapter_touch_config_t touch_config = ESP_LV_ADAPTER_TOUCH_DEFAULT_CONFIG(d, touch_panel);
  esp_lv_adapter_register_touch(&touch_config);

  bsp_display_brightness_init();
  lv_display_add_event_cb(d, even_rows, LV_EVENT_INVALIDATE_AREA, nullptr);
  lv_display_add_event_cb(d, on_refresh, LV_EVENT_REFR_START, nullptr);
  lv_display_add_event_cb(d, on_refresh, LV_EVENT_REFR_READY, nullptr);
  ESP_ERROR_CHECK(esp_lv_adapter_start());
  stats_start = esp_timer_get_time();
  return d;
}

void display_turn(int quarters) {
  // The panel turns the picture while it stores it, so this costs no time per frame. The touch
  // panel has the same axes as the panel's memory and needs the same values.
  struct Axes {
    bool swap, mirror_x, mirror_y;
  };
  constexpr Axes kAxes[] = {{true, false, true}, {false, true, true}, {true, true, false}, {false, false, false}};
  const Axes& a = kAxes[quarters & 3];
  ESP_ERROR_CHECK_WITHOUT_ABORT(esp_lcd_panel_swap_xy(panel, a.swap));
  ESP_ERROR_CHECK_WITHOUT_ABORT(esp_lcd_panel_mirror(panel, a.mirror_x, a.mirror_y));
  esp_lcd_touch_set_swap_xy(touch_panel, a.swap);
  esp_lcd_touch_set_mirror_x(touch_panel, a.mirror_x);
  esp_lcd_touch_set_mirror_y(touch_panel, a.mirror_y);
}

void display_brightness(int percent) { bsp_display_brightness_set(percent); }

DisplayLock::DisplayLock() { esp_lv_adapter_lock(-1); }
DisplayLock::~DisplayLock() { esp_lv_adapter_unlock(); }

void frame_rendered(float ms) {
  ++frames;
  render_us += uint32_t(ms * 1000);
}

FrameStats frame_stats() {
  const int64_t now = esp_timer_get_time();
  const float n = float(frames.exchange(0)), seconds = float(now - stats_start) / 1e6f;
  stats_start = now;
  const float r = float(render_us.exchange(0)), f = float(flush_us.exchange(0));
  if (n == 0) return {};
  return {n / seconds, r / n / 1000, f / n / 1000};
}

}  // namespace device
