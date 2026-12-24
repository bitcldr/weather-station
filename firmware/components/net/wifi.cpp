#include "wifi.h"

#include <esp_event.h>
#include <esp_log.h>
#include <esp_netif.h>
#include <esp_timer.h>
#include <esp_wifi.h>
#include <nvs.h>

#include <algorithm>
#include <atomic>
#include <cstring>

namespace net {
namespace {

constexpr char kTag[] = "wifi";
constexpr char kSpace[] = "wifi", kKey[] = "network";
constexpr int kTrialAttempts = 3;  // the first attempt can fail by chance
constexpr int kFirstWaitMs = 1000, kLongestWaitMs = 30000;

// Stored by us and not by the driver: the driver says "ok" but does not write a network to flash if
// it already holds the same one in memory, and that is always so after a trial.
struct Network {
  uint8_t ssid[32], password[64];
};

std::atomic<Link> state{Link::Connecting};
std::atomic<Trial> trial{Trial::None};
std::atomic<int> phones{0};
std::atomic<bool> setup{false};  // while true, only wifi_try() connects
std::atomic<bool> leaving{false};
int attempts = 0, wait_ms = kFirstWaitMs;
esp_timer_handle_t retry;

Trial reason_of(int reason) {
  switch (reason) {
    case WIFI_REASON_NO_AP_FOUND:
    case WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD:
    case WIFI_REASON_BEACON_TIMEOUT:
      return Trial::NotFound;
    default:  // also a network that is there but needs a password
      return Trial::WrongPassword;
  }
}

void on_disconnected(int reason) {
  state = Link::Offline;
  if (setup) {
    if (leaving.exchange(false)) return;
    if (trial == Trial::Ok) esp_wifi_connect();  // the city search still needs it
    if (trial != Trial::Connecting) return;
    ESP_LOGI(kTag, "trial attempt failed, reason %d", reason);
    if (++attempts < kTrialAttempts) {
      esp_wifi_connect();
    } else {
      trial = reason_of(reason);
    }
    return;
  }
  ESP_LOGI(kTag, "disconnected, reason %d, next attempt in %d ms", reason, wait_ms);
  esp_timer_stop(retry);
  esp_timer_start_once(retry, uint64_t(wait_ms) * 1000);
  wait_ms = std::min(wait_ms * 2, kLongestWaitMs);
}

void on_wifi(void*, esp_event_base_t, int32_t id, void* data) {
  switch (id) {
    case WIFI_EVENT_STA_START:
      if (!setup) esp_wifi_connect();
      break;
    case WIFI_EVENT_STA_DISCONNECTED:
      on_disconnected(static_cast<wifi_event_sta_disconnected_t*>(data)->reason);
      break;
    case WIFI_EVENT_AP_STACONNECTED: ++phones; break;
    case WIFI_EVENT_AP_STADISCONNECTED: phones = std::max(phones - 1, 0); break;
    default: break;
  }
}

void on_address(void*, esp_event_base_t, int32_t, void*) {
  ESP_LOGI(kTag, "connected");
  wait_ms = kFirstWaitMs;
  state = Link::Online;
  if (trial == Trial::Connecting) trial = Trial::Ok;
}

void init() {
  static bool done = false;
  if (done) return;
  done = true;
  ESP_ERROR_CHECK(esp_netif_init());
  const esp_err_t loop = esp_event_loop_create_default();
  if (loop != ESP_ERR_INVALID_STATE) ESP_ERROR_CHECK(loop);  // another part may own it already
  esp_netif_create_default_wifi_sta();
  esp_netif_create_default_wifi_ap();
  const wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
  ESP_ERROR_CHECK(esp_wifi_init(&config));
  ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
  ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi, nullptr));
  ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_address, nullptr));
  esp_timer_create_args_t timer = {};
  timer.callback = [](void*) {
    if (!setup) esp_wifi_connect();
  };
  timer.name = "wifi_retry";
  ESP_ERROR_CHECK(esp_timer_create(&timer, &retry));
}

void connect_options(wifi_config_t& c) {
  c.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;  // the strongest of several access points
  c.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
  c.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
  c.sta.pmf_cfg.capable = true;
}

bool load(Network& n) {
  nvs_handle_t h;
  if (nvs_open(kSpace, NVS_READONLY, &h) != ESP_OK) return false;
  size_t size = sizeof n;
  const bool ok = nvs_get_blob(h, kKey, &n, &size) == ESP_OK && size == sizeof n;
  nvs_close(h);
  return ok;
}

}  // namespace

bool wifi_start() {
  Network n;
  if (!load(n)) return false;
  init();
  setup = false;
  wifi_config_t c = {};
  std::memcpy(c.sta.ssid, n.ssid, sizeof n.ssid);
  std::memcpy(c.sta.password, n.password, sizeof n.password);
  connect_options(c);
  ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
  ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &c));
  ESP_ERROR_CHECK(esp_wifi_start());
  return true;
}

Link link() { return state; }

void wifi_prepare_setup() {
  init();
  setup = true;
  phones = 0;
  trial = Trial::None;
  esp_timer_stop(retry);
  esp_wifi_disconnect();  // a running connection attempt would block the search for networks
  ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
  ESP_ERROR_CHECK(esp_wifi_start());
}

void wifi_open_access_point(const std::string& ssid, const std::string& password) {
  ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
  wifi_config_t c = {};
  ssid.copy(reinterpret_cast<char*>(c.ap.ssid), sizeof c.ap.ssid);
  c.ap.ssid_len = uint8_t(ssid.size());
  password.copy(reinterpret_cast<char*>(c.ap.password), sizeof c.ap.password - 1);
  c.ap.authmode = WIFI_AUTH_WPA2_PSK;
  c.ap.max_connection = 2;
  c.ap.channel = 1;
  ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &c));
}

void wifi_close_access_point() {
  ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_set_mode(WIFI_MODE_STA));
  trial = Trial::None;
  setup = false;
  if (state != Link::Online) esp_wifi_connect();
}

bool wifi_phone_connected() { return phones > 0; }

bool wifi_try(const std::string& ssid, const std::string& password) {
  wifi_config_t c = {};
  if (ssid.empty() || ssid.size() > sizeof c.sta.ssid || password.size() > sizeof c.sta.password) return false;
  ssid.copy(reinterpret_cast<char*>(c.sta.ssid), sizeof c.sta.ssid);
  password.copy(reinterpret_cast<char*>(c.sta.password), sizeof c.sta.password);
  connect_options(c);
  trial = Trial::None;  // events of the old connection do not count
  attempts = 0;
  leaving = state == Link::Online;  // only a live connection reports that it ended
  esp_wifi_disconnect();
  if (esp_wifi_set_config(WIFI_IF_STA, &c) != ESP_OK) return false;
  trial = Trial::Connecting;
  if (esp_wifi_connect() == ESP_OK) return true;
  trial = Trial::None;
  return false;
}

Trial wifi_trial() { return trial; }

bool wifi_keep() {
  wifi_config_t c = {};
  if (esp_wifi_get_config(WIFI_IF_STA, &c) != ESP_OK) return false;
  Network n;
  std::memcpy(n.ssid, c.sta.ssid, sizeof n.ssid);
  std::memcpy(n.password, c.sta.password, sizeof n.password);
  nvs_handle_t h;
  if (nvs_open(kSpace, NVS_READWRITE, &h) != ESP_OK) return false;
  const bool ok = nvs_set_blob(h, kKey, &n, sizeof n) == ESP_OK && nvs_commit(h) == ESP_OK;
  nvs_close(h);
  return ok;
}

void wifi_forget() {
  nvs_handle_t h;
  if (nvs_open(kSpace, NVS_READWRITE, &h) != ESP_OK) return;
  nvs_erase_all(h);
  nvs_commit(h);
  nvs_close(h);
}

}  // namespace net
