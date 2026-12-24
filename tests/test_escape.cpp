#include <doctest/doctest.h>

#include "text_escape.h"

TEST_CASE("escape: a city name in an address") {
  CHECK(url_encode("São Paulo") == "S%C3%A3o%20Paulo");
  CHECK(url_encode("a&b=c?d#e/f+g%") == "a%26b%3Dc%3Fd%23e%2Ff%2Bg%25");
  CHECK(url_encode("A-z_0.9~") == "A-z_0.9~");
  CHECK(url_encode("") == "");
}

TEST_CASE("escape: a network in a QR code") {
  CHECK(wifi_qr("My;Net", "a:b\\c\"d") == "WIFI:T:WPA;S:My\\;Net;P:a\\:b\\\\c\\\"d;;");
  CHECK(wifi_qr("a,b", "x y") == "WIFI:T:WPA;S:a\\,b;P:x y;;");
}
