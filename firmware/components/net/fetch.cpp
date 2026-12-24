#include "fetch.h"

#include <esp_event.h>
#include <esp_log.h>
#include <esp_netif.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <atomic>
#include <ctime>
#include <mutex>
#include <string>

#include "http.h"
#include "policy.h"
#include "timesync.h"
#include "wifi.h"

namespace net {
namespace {

constexpr char kTag[] = "forecast";
TaskHandle_t task = nullptr;
std::mutex guard;  // for the three values below
std::string address;
std::function<void(const Forecast&)> report;
uint32_t place = 0;  // counts the changes of the place
std::atomic<bool> paused{false};
std::atomic<int> failures{0};

bool request() {
  std::string url;
  uint32_t asked;
  {
    const std::lock_guard lock(guard);
    url = address;
    asked = place;
  }
  static Forecast f;  // too large for the stack
  if (!parse_forecast(http_get(url), time(nullptr), f)) return false;
  ESP_LOGI(kTag, "weather now: %d", int(f.current.weather));
  const std::lock_guard lock(guard);
  if (asked == place) report(f);  // not the weather of the old place
  return true;
}

void run(void*) {
  for (;;) {
    while (paused || link() != Link::Online || !time_valid()) vTaskDelay(pdMS_TO_TICKS(500));
    ulTaskNotifyTake(pdTRUE, 0);  // the request below answers all earlier calls
    const bool ok = request();
    failures = ok ? 0 : failures + 1;
    const int wait = refresh_delay_s(failures);
    ESP_LOGI(kTag, "%s, next request in %d s", ok ? "received" : "request failed", wait);
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(wait * 1000));
  }
}

}  // namespace

void fetch_start(const Settings& s, std::function<void(const Forecast&)> on_forecast) {
  {
    const std::lock_guard lock(guard);
    address = forecast_url(s.lat, s.lon);
    report = std::move(on_forecast);
    ++place;
  }
  failures = 0;
  paused = false;
  if (task) return fetch_now();
  // The other core draws.
  if (xTaskCreatePinnedToCore(run, "forecast", 10 * 1024, nullptr, 3, &task, 0) != pdPASS) abort();
  ESP_ERROR_CHECK(esp_event_handler_register(
      IP_EVENT, IP_EVENT_STA_GOT_IP, [](void*, esp_event_base_t, int32_t, void*) { fetch_now(); }, nullptr));
}

void fetch_now() {
  if (task) xTaskNotifyGive(task);
}

void fetch_pause() {
  paused = true;
  const std::lock_guard lock(guard);
  ++place;
}

bool fetch_failing() { return failures >= 2; }

}  // namespace net
