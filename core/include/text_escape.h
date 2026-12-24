#pragma once
#include <string>
#include <string_view>

std::string url_encode(std::string_view utf8);
// The text of a QR code that connects a phone to a network.
std::string wifi_qr(std::string_view ssid, std::string_view password);
