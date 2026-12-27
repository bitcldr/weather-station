// The power key belongs to the power chip. Registers from the X-Powers data sheet AXP2101 V1.4.
#include "keys.h"

#include <driver/gpio.h>
#include <esp_err.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include "i2c_chip.h"

namespace device {
namespace {

constexpr gpio_num_t kCustomPin = GPIO_NUM_18, kBootPin = GPIO_NUM_0;  // low while pressed
constexpr uint8_t kKeyEvents = 0x49, kShortPress = 1 << 3, kAllKeyEvents = 0x0f;
constexpr int64_t kReadEveryUs = 10000, kAskChipEveryUs = 100000;

QueueHandle_t presses;

// Not in the drawing loop, because one frame can take longer than a short press.
void read_pins(void*) {
  static Button custom, boot;
  const uint32_t ms = uint32_t(esp_timer_get_time() / 1000);
  const auto read = [ms](Button& b, gpio_num_t pin, Key key) {
    const KeyPress p{key, b.update(gpio_get_level(pin) == 0, ms)};
    if (p.press != Press::None) xQueueSend(presses, &p, 0);
  };
  read(custom, kCustomPin, Key::Custom);
  read(boot, kBootPin, Key::Boot);
}

// The chip remembers a press until somebody clears it.
bool power_pressed() {
  static const I2cChip chip(0x34);
  uint8_t events = 0;
  if (!chip.read(kKeyEvents, &events, 1) || !(events & kAllKeyEvents)) return false;
  const uint8_t clear[] = {kKeyEvents, uint8_t(events & kAllKeyEvents)};
  chip.write(clear, sizeof clear);
  return events & kShortPress;
}

}  // namespace

void keys_start() {
  presses = xQueueCreate(8, sizeof(KeyPress));
  gpio_config_t pins = {};
  pins.pin_bit_mask = 1ULL << kCustomPin | 1ULL << kBootPin;
  pins.mode = GPIO_MODE_INPUT;
  pins.pull_up_en = GPIO_PULLUP_ENABLE;
  ESP_ERROR_CHECK(gpio_config(&pins));
  power_pressed();  // forget the press that switched the board on
  esp_timer_create_args_t args = {};
  args.callback = read_pins;
  args.name = "keys";
  args.skip_unhandled_events = true;
  esp_timer_handle_t timer;
  ESP_ERROR_CHECK(esp_timer_create(&args, &timer));
  ESP_ERROR_CHECK(esp_timer_start_periodic(timer, kReadEveryUs));
}

std::optional<KeyPress> keys_next() {
  static int64_t next_ask = 0;
  KeyPress p;
  if (xQueueReceive(presses, &p, 0) == pdTRUE) return p;
  const int64_t now = esp_timer_get_time();
  if (now < next_ask) return {};
  next_ask = now + kAskChipEveryUs;
  if (power_pressed()) return KeyPress{Key::Power, Press::Short};
  return {};
}

}  // namespace device
