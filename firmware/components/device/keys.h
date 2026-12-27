#pragma once
#include <optional>

#include "buttons.h"

namespace device {

enum class Key : uint8_t { Power, Custom, Boot };
struct KeyPress {
  Key key;
  Press press;
};

void keys_start();
// The oldest press that nobody asked for yet. Never waits. The power key has only short presses,
// because the power chip cuts the power when somebody holds it for 8 seconds.
std::optional<KeyPress> keys_next();

}  // namespace device
