#pragma once
#include <driver/i2c_master.h>

#include <cstddef>
#include <cstdint>

#include "bsp/esp-bsp.h"

namespace device {

// One chip on the board's shared I2C bus. A failed transfer returns false, and the next one tries again.
class I2cChip {
 public:
  explicit I2cChip(uint16_t address) {
    i2c_device_config_t config = {};
    config.device_address = address;
    config.scl_speed_hz = 400000;
    if (bsp_i2c_init() != ESP_OK || i2c_master_bus_add_device(bsp_i2c_get_handle(), &config, &chip_) != ESP_OK)
      chip_ = nullptr;
  }
  bool read(uint8_t reg, uint8_t* data, size_t size) const {
    return chip_ && i2c_master_transmit_receive(chip_, &reg, 1, data, size, kTimeoutMs) == ESP_OK;
  }
  bool write(const uint8_t* reg_and_data, size_t size) const {
    return chip_ && i2c_master_transmit(chip_, reg_and_data, size, kTimeoutMs) == ESP_OK;
  }

 private:
  static constexpr int kTimeoutMs = 50;
  i2c_master_dev_handle_t chip_ = nullptr;
};

}  // namespace device
