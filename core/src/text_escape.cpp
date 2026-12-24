#include "text_escape.h"

#include <cstring>

std::string url_encode(std::string_view utf8) {
  constexpr char kHex[] = "0123456789ABCDEF";
  std::string out;
  for (const char c : utf8) {
    const auto b = static_cast<unsigned char>(c);
    // Not isalnum(), because its result depends on the language settings of the system.
    const bool plain = (b >= 'a' && b <= 'z') || (b >= 'A' && b <= 'Z') || (b >= '0' && b <= '9') ||
                       b == '-' || b == '_' || b == '.' || b == '~';
    if (plain) {
      out += c;
    } else {
      out += '%';
      out += kHex[b >> 4];
      out += kHex[b & 15];
    }
  }
  return out;
}

std::string wifi_qr(std::string_view ssid, std::string_view password) {
  const auto escape = [](std::string_view text) {
    std::string out;
    for (const char c : text) {
      if (std::strchr("\\;,:\"", c)) out += '\\';
      out += c;
    }
    return out;
  };
  return "WIFI:T:WPA;S:" + escape(ssid) + ";P:" + escape(password) + ";;";
}
