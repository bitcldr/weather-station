#include "storage.h"

#include <esp_err.h>
#include <esp_log.h>
#include <esp_rom_crc.h>
#include <nvs.h>
#include <nvs_flash.h>

#include <cstring>
#include <memory>
#include <type_traits>

namespace device {
namespace {

constexpr char kTag[] = "storage", kSpace[] = "weather", kSettings[] = "settings", kForecast[] = "forecast", kSound[] = "sound";
// Raise a number when the structure changes. Old data then counts as missing.
constexpr uint16_t kSettingsVersion = 1, kForecastVersion = 1, kSoundVersion = 1;

struct Header {
  uint16_t version;
  uint32_t crc32;
  int64_t saved_at;
};

template <typename T>
struct Block {
  Header header;
  T data;
};

template <typename T>
uint32_t checksum(const Block<T>& b) {
  const uint32_t crc = esp_rom_crc32_le(0, reinterpret_cast<const uint8_t*>(&b.header.saved_at), sizeof b.header.saved_at);
  return esp_rom_crc32_le(crc, reinterpret_cast<const uint8_t*>(&b.data), sizeof b.data);
}

// Blocks live on the heap, because a forecast is too large for most task stacks.
template <typename T>
std::unique_ptr<Block<T>> load(const char* key, uint16_t version) {
  static_assert(std::is_trivially_copyable_v<T>);
  nvs_handle_t h;
  if (nvs_open(kSpace, NVS_READONLY, &h) != ESP_OK) return nullptr;  // nothing was ever stored
  auto b = std::make_unique<Block<T>>();
  size_t size = sizeof *b;
  const esp_err_t err = nvs_get_blob(h, key, b.get(), &size);
  nvs_close(h);
  if (err != ESP_OK || size != sizeof *b || b->header.version != version || b->header.crc32 != checksum(*b))
    return nullptr;
  return b;
}

template <typename T>
bool save(const char* key, uint16_t version, const T& data, int64_t now) {
  auto b = std::make_unique<Block<T>>();
  b->data = data;
  b->header.version = version;
  b->header.saved_at = now;
  b->header.crc32 = checksum(*b);
  nvs_handle_t h;
  esp_err_t err = nvs_open(kSpace, NVS_READWRITE, &h);
  if (err == ESP_OK) {
    err = nvs_set_blob(h, key, b.get(), sizeof *b);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
  }
  if (err != ESP_OK) ESP_LOGE(kTag, "%s not saved: %s", key, esp_err_to_name(err));
  return err == ESP_OK;
}

void remove(const char* key) {
  nvs_handle_t h;
  if (nvs_open(kSpace, NVS_READWRITE, &h) != ESP_OK) return;
  nvs_erase_key(h, key);
  nvs_commit(h);
  nvs_close(h);
}

}  // namespace

void storage_start() {
  esp_err_t err = nvs_flash_init();
  if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    ESP_ERROR_CHECK(nvs_flash_erase());
    err = nvs_flash_init();
  }
  ESP_ERROR_CHECK(err);
}

bool load_settings(Settings& out) {
  const auto b = load<Settings>(kSettings, kSettingsVersion);
  if (b) out = b->data;
  return b != nullptr;
}

bool save_settings(const Settings& s) {
  const auto old = load<Settings>(kSettings, kSettingsVersion);
  if (!old || old->data.lat != s.lat || old->data.lon != s.lon) remove(kForecast);
  return save(kSettings, kSettingsVersion, s, 0);
}

void clear_settings() {
  remove(kSettings);
  remove(kForecast);
}

bool load_sound(SoundSettings& out) {
  const auto b = load<SoundSettings>(kSound, kSoundVersion);
  if (b) out = b->data;
  return b != nullptr;
}

bool save_sound(const SoundSettings& s) { return save(kSound, kSoundVersion, s, 0); }

bool load_forecast(Forecast& out) {
  const auto b = load<Forecast>(kForecast, kForecastVersion);
  if (b) out = b->data;
  return b != nullptr;
}

bool save_forecast(const Forecast& f, int64_t now) {
  if (const auto old = load<Forecast>(kForecast, kForecastVersion)) {
    const int64_t age = now - old->header.saved_at;
    if (age >= 0 && age < 3600) return false;  // a negative age means that the clock was wrong
  }
  return save(kForecast, kForecastVersion, f, now);
}

}  // namespace device
