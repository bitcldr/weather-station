#include "http.h"

#include <esp_crt_bundle.h>
#include <esp_http_client.h>

namespace net {

std::string http_get(const std::string& url) {
  constexpr size_t kMaxReply = 32 * 1024;
  struct Reply {
    std::string text;
    bool too_long = false;
  } reply;
  esp_http_client_config_t c = {};
  c.url = url.c_str();
  c.crt_bundle_attach = esp_crt_bundle_attach;
  c.timeout_ms = 15000;
  c.user_data = &reply;
  c.event_handler = [](esp_http_client_event_t* e) {
    auto& r = *static_cast<Reply*>(e->user_data);
    if (e->event_id != HTTP_EVENT_ON_DATA || r.too_long) return ESP_OK;
    if (r.text.size() + size_t(e->data_len) > kMaxReply) {
      r.too_long = true;
      return ESP_FAIL;
    }
    r.text.append(static_cast<const char*>(e->data), size_t(e->data_len));
    return ESP_OK;
  };
  esp_http_client_handle_t h = esp_http_client_init(&c);
  if (!h) return "";
  const bool ok = esp_http_client_perform(h) == ESP_OK && esp_http_client_get_status_code(h) == 200;
  esp_http_client_cleanup(h);
  return ok && !reply.too_long ? reply.text : "";
}

}  // namespace net
