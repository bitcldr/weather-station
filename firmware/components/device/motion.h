#pragma once
#include <optional>

// The motion sensor QMI8658C.
namespace device {

// Gravity in g, along the unturned screen: x to the right, y down, z into the screen.
struct Gravity {
  float x, y, z;
};
std::optional<Gravity> gravity_read();

}  // namespace device
