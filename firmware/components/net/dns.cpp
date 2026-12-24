#include "dns.h"

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <lwip/sockets.h>

#include <atomic>
#include <cstdint>
#include <cstring>

namespace net {
namespace {

constexpr int kHeader = 12, kMaxMessage = 512;
std::atomic<bool> running{false};
std::atomic<bool> alive{false};

// Turns a question into its answer in place. Returns the new length, or 0 for no answer.
int answer(uint8_t* m, int size) {
  if (size < kHeader || m[2] & 0x80 || m[4] != 0 || m[5] != 1) return 0;  // only one plain question
  int at = kHeader;
  while (at < size && m[at] != 0) {
    if (m[at] > 63) return 0;
    at += m[at] + 1;
  }
  const int end = at + 5;  // the zero, the type and the class
  if (end > size) return 0;
  const bool ipv4 = m[at + 1] == 0 && m[at + 2] == 1;
  m[2] = uint8_t(0x84 | (m[2] & 1));  // an answer, from the owner of the name
  m[3] = 0;
  std::memset(m + 6, 0, 6);
  if (!ipv4) return end;  // no such address, for example for IPv6
  constexpr uint8_t kAnswer[] = {0xC0, kHeader, 0, 1, 0, 1, 0, 0, 0, 10, 0, 4, 192, 168, 4, 1};
  if (end + int(sizeof kAnswer) > kMaxMessage) return 0;
  std::memcpy(m + end, kAnswer, sizeof kAnswer);
  m[7] = 1;
  return end + int(sizeof kAnswer);
}

void run(void*) {
  const int s = socket(AF_INET, SOCK_DGRAM, 0);
  sockaddr_in me = {};
  me.sin_family = AF_INET;
  me.sin_port = htons(53);
  me.sin_addr.s_addr = inet_addr("192.168.4.1");  // not on the home network
  const timeval wait = {0, 500000};
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
  if (s >= 0 && bind(s, reinterpret_cast<sockaddr*>(&me), sizeof me) == 0) {
    static uint8_t m[kMaxMessage];
    while (running) {
      sockaddr_in from;
      socklen_t from_size = sizeof from;
      const int size = recvfrom(s, m, sizeof m, 0, reinterpret_cast<sockaddr*>(&from), &from_size);
      const int reply = size > 0 ? answer(m, size) : 0;
      if (reply > 0) sendto(s, m, size_t(reply), 0, reinterpret_cast<sockaddr*>(&from), from_size);
    }
  }
  if (s >= 0) close(s);
  alive = false;
  vTaskDelete(nullptr);
}

}  // namespace

void dns_start() {
  if (alive.exchange(true)) return;
  running = true;
  if (xTaskCreatePinnedToCore(run, "dns", 3072, nullptr, 4, nullptr, 0) != pdPASS) alive = false;  // or dns_stop() waits forever
}
void dns_stop() {
  running = false;
  while (alive) vTaskDelay(pdMS_TO_TICKS(50));
}

}  // namespace net
