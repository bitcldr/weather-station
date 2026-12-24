// Runs on the board. The real settings and forecast on it are removed.
#include <driver/i2c_master.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <nvs.h>
#include <unity.h>

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "bsp/esp-bsp.h"
#include "clock_chip.h"
#include "motion.h"
#include "power.h"
#include "storage.h"
#include "wifi.h"

namespace {

constexpr int64_t kNow = 1782031200;  // 2026-06-21 08:40 UTC

Settings sample() {
  Settings s{};
  std::strcpy(s.city, "Sample \"Town\" Ä");
  s.lat = 51.5, s.lon = -0.12, s.clock_24h = true, s.brightness = 70;
  return s;
}

std::unique_ptr<Forecast> forecast(float temp) {  // too large for the stack
  auto f = std::make_unique<Forecast>();
  f->fetched_at = kNow;
  f->hour_count = 170;
  f->day_count = 7;
  f->hours[169] = {kNow, temp, 12, 20, Weather::Snow};
  return f;
}

void change_byte(const char* key, size_t at) {
  nvs_handle_t h;
  TEST_ESP_OK(nvs_open("weather", NVS_READWRITE, &h));
  size_t size = 0;
  TEST_ESP_OK(nvs_get_blob(h, key, nullptr, &size));
  std::vector<uint8_t> b(size);
  TEST_ESP_OK(nvs_get_blob(h, key, b.data(), &size));
  b[at < size ? at : size - 1] ^= 1;
  TEST_ESP_OK(nvs_set_blob(h, key, b.data(), size));
  TEST_ESP_OK(nvs_commit(h));
  nvs_close(h);
}

void settings_survive() {
  device::clear_settings();
  Settings got{};
  got.brightness = 33;
  TEST_ASSERT_FALSE(device::load_settings(got));
  TEST_ASSERT_EQUAL(33, got.brightness);
  TEST_ASSERT_TRUE(device::save_settings(sample()));
  TEST_ASSERT_TRUE(device::load_settings(got));
  TEST_ASSERT_EQUAL_STRING(sample().city, got.city);
  TEST_ASSERT_TRUE(got.lat == 51.5 && got.lon == -0.12);
  TEST_ASSERT_TRUE(got.clock_24h && !got.fahrenheit);
  TEST_ASSERT_EQUAL(70, got.brightness);
  device::clear_settings();
  TEST_ASSERT_FALSE(device::load_settings(got));
}

void damaged_blocks_do_not_load() {
  for (size_t at : {size_t(0), size_t(100000)}) {  // the version number, then the last byte
    device::clear_settings();
    TEST_ASSERT_TRUE(device::save_settings(sample()));
    change_byte("settings", at);
    Settings got{};
    TEST_ASSERT_FALSE(device::load_settings(got));
    TEST_ASSERT_EQUAL(0, got.brightness);
  }
}

void forecast_once_per_hour() {
  device::clear_settings();
  TEST_ASSERT_TRUE(device::save_settings(sample()));
  auto got = std::make_unique<Forecast>();
  TEST_ASSERT_FALSE(device::load_forecast(*got));
  TEST_ASSERT_TRUE(device::save_forecast(*forecast(1), kNow));
  TEST_ASSERT_FALSE(device::save_forecast(*forecast(2), kNow + 3599));
  TEST_ASSERT_TRUE(device::load_forecast(*got));
  TEST_ASSERT_EQUAL(1, int(got->hours[169].temp_c));
  TEST_ASSERT_TRUE(device::save_forecast(*forecast(3), kNow + 3600));
  TEST_ASSERT_TRUE(device::load_forecast(*got));
  TEST_ASSERT_EQUAL(3, int(got->hours[169].temp_c));
  TEST_ASSERT_TRUE(device::save_forecast(*forecast(4), kNow));  // the clock was wrong before
}

void new_place_removes_forecast() {
  auto got = std::make_unique<Forecast>();
  device::clear_settings();
  Settings s = sample();
  TEST_ASSERT_TRUE(device::save_settings(s));
  TEST_ASSERT_TRUE(device::save_forecast(*forecast(1), kNow));
  s.brightness = 20;
  TEST_ASSERT_TRUE(device::save_settings(s));
  TEST_ASSERT_TRUE(device::load_forecast(*got));
  s.lat = 40;
  TEST_ASSERT_TRUE(device::save_settings(s));
  TEST_ASSERT_FALSE(device::load_forecast(*got));
}

void clock_keeps_time() {
  for (int64_t t : {kNow, int64_t(1798761598), int64_t(1835395199)}) {  // also a new year and a leap day
    device::rtc_write(t);
    auto got = device::rtc_read();
    TEST_ASSERT_TRUE(got.has_value());
    TEST_ASSERT_INT_WITHIN(1, 0, int(*got - (t)));
    vTaskDelay(pdMS_TO_TICKS(3000));
    got = device::rtc_read();
    TEST_ASSERT_TRUE(got.has_value());
    TEST_ASSERT_INT_WITHIN(1, 0, int(*got - (t + 3)));
  }
}

void write_chip(uint8_t reg, uint8_t value) {
  i2c_device_config_t config = {};
  config.device_address = 0x51;
  config.scl_speed_hz = 400000;
  i2c_master_dev_handle_t chip;
  TEST_ESP_OK(i2c_master_bus_add_device(bsp_i2c_get_handle(), &config, &chip));
  const uint8_t data[] = {reg, value};
  TEST_ESP_OK(i2c_master_transmit(chip, data, 2, 100));
  TEST_ESP_OK(i2c_master_bus_rm_device(chip));
}

void clock_leaves_12_hour_mode() {
  write_chip(0x00, 0x02);
  const int64_t evening = kNow + 12 * 3600;  // 20:40
  device::rtc_write(evening);
  const auto got = device::rtc_read();
  TEST_ASSERT_TRUE(got.has_value());
  TEST_ASSERT_INT_WITHIN(1, 0, int(*got - evening));
  vTaskDelay(pdMS_TO_TICKS(100));
  const uint8_t reg = 0;
  uint8_t mode = 0xFF;
  i2c_device_config_t config = {};
  config.device_address = 0x51;
  config.scl_speed_hz = 400000;
  i2c_master_dev_handle_t chip;
  TEST_ESP_OK(i2c_master_bus_add_device(bsp_i2c_get_handle(), &config, &chip));
  TEST_ESP_OK(i2c_master_transmit_receive(chip, &reg, 1, &mode, 1, 100));
  TEST_ESP_OK(i2c_master_bus_rm_device(chip));
  TEST_ASSERT_EQUAL(0, mode & 0x22);  // 24 hours, and not stopped
}

// Runs last, so that the chip does not keep a test date as if it were the real time.
void stopped_clock_gives_nothing() {
  write_chip(0x00, 0x58);  // The flag cannot be written. A software reset sets it, as a power loss does.
  TEST_ASSERT_FALSE(device::rtc_read().has_value());
}

void gravity_is_one_g() {
  device::gravity_read();  // starts the sensor
  for (int i = 0; i < 5; ++i) {
    vTaskDelay(pdMS_TO_TICKS(100));
    const auto g = device::gravity_read();
    TEST_ASSERT_TRUE(g.has_value());
    printf("gravity %.2f %.2f %.2f\n", g->x, g->y, g->z);
    if (i > 0) TEST_ASSERT_FLOAT_WITHIN(.1f, 1, std::sqrt(g->x * g->x + g->y * g->y + g->z * g->z));
  }
}

void power_is_plausible() {
  const device::Power p = device::power_read();
  printf("on battery %d, %d percent\n", p.on_battery, p.pct);
  TEST_ASSERT_FALSE(p.on_battery);  // the test needs the USB cable
  TEST_ASSERT_LESS_OR_EQUAL(100, p.pct);
}

}  // namespace

bool flash_holds(const std::string& text) {
  nvs_iterator_t it = nullptr;
  bool found = false;
  for (esp_err_t e = nvs_entry_find(NVS_DEFAULT_PART_NAME, nullptr, NVS_TYPE_BLOB, &it); e == ESP_OK;
       e = nvs_entry_next(&it)) {
    nvs_entry_info_t info;
    nvs_handle_t h;
    nvs_entry_info(it, &info);
    if (nvs_open(info.namespace_name, NVS_READONLY, &h) != ESP_OK) continue;
    size_t size = 0;
    nvs_get_blob(h, info.key, nullptr, &size);
    std::string data(size, '\0');
    if (nvs_get_blob(h, info.key, data.data(), &size) == ESP_OK && data.find(text) != std::string::npos) found = true;
    nvs_close(h);
  }
  nvs_release_iterator(it);
  return found;
}

void kept_network_is_in_flash() {
  net::wifi_forget();
  TEST_ASSERT_FALSE(net::wifi_start());  // nothing stored, so the setup must open
  net::wifi_prepare_setup();
  TEST_ASSERT_TRUE(net::wifi_try("test-net-7f3a", "test-password"));
  for (int i = 0; i < 300 && net::wifi_trial() == net::Trial::Connecting; ++i) vTaskDelay(pdMS_TO_TICKS(100));
  TEST_ASSERT_EQUAL(int(net::Trial::NotFound), int(net::wifi_trial()));
  TEST_ASSERT_FALSE(flash_holds("test-net-7f3a"));  // a trial must not replace the stored network
  TEST_ASSERT_TRUE(net::wifi_keep());
  TEST_ASSERT_TRUE(flash_holds("test-net-7f3a"));
  TEST_ASSERT_TRUE(flash_holds("test-password"));
}

extern "C" void app_main() {
  ESP_ERROR_CHECK(bsp_i2c_init());
  device::storage_start();
  UNITY_BEGIN();
  RUN_TEST(settings_survive);
  RUN_TEST(damaged_blocks_do_not_load);
  RUN_TEST(forecast_once_per_hour);
  RUN_TEST(new_place_removes_forecast);
  RUN_TEST(clock_keeps_time);
  RUN_TEST(clock_leaves_12_hour_mode);
  RUN_TEST(stopped_clock_gives_nothing);
  RUN_TEST(gravity_is_one_g);
  RUN_TEST(power_is_plausible);
  RUN_TEST(kept_network_is_in_flash);
  UNITY_END();
  esp_wifi_restore();
  net::wifi_forget();
  device::clear_settings();
}
