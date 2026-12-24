#include "timesync.h"

#include <esp_event.h>
#include <esp_log.h>
#include <esp_netif.h>
#include <esp_netif_sntp.h>
#include <esp_sntp.h>

#include <ctime>

namespace net {
namespace {
constexpr int64_t kEarliest = 1766534400;  // 2025-12-24, before this program existed
std::function<void(int64_t)> report;
}  // namespace

void time_start(std::function<void(int64_t utc)> on_sync) {
  report = std::move(on_sync);
  ESP_ERROR_CHECK(esp_netif_init());
  const esp_err_t loop = esp_event_loop_create_default();
  if (loop != ESP_ERR_INVALID_STATE) ESP_ERROR_CHECK(loop);
  esp_sntp_config_t c = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
  c.sync_cb = [](timeval* t) {
    ESP_LOGI("time", "set from the internet");
    report(t->tv_sec);
  };
  ESP_ERROR_CHECK(esp_netif_sntp_init(&c));
  // Without a network the waits between two attempts grow, so a new connection starts them again.
  ESP_ERROR_CHECK(esp_event_handler_register(
      IP_EVENT, IP_EVENT_STA_GOT_IP, [](void*, esp_event_base_t, int32_t, void*) { esp_sntp_restart(); }, nullptr));
}

bool time_valid() { return time(nullptr) > kEarliest; }

}  // namespace net
