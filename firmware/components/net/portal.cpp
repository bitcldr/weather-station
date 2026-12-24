#include "portal.h"

#include <cJSON.h>
#include <esp_crt_bundle.h>
#include <esp_http_client.h>
#include <esp_http_server.h>
#include <esp_log.h>
#include <esp_mac.h>
#include <esp_random.h>
#include <esp_timer.h>
#include <esp_wifi.h>
#include <lwip/sockets.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <memory>
#include <vector>

#include "dns.h"
#include "text_escape.h"
#include "wifi.h"

extern const char kPage[] asm("_binary_setup_html_start");

namespace net {
namespace {

constexpr char kTag[] = "portal", kAddress[] = "http://192.168.4.1/";
constexpr size_t kMaxBody = 1024, kMaxReply = 32 * 1024;
constexpr int64_t kLastReplyUs = 1500000;  // time for the last answer to reach the phone

httpd_handle_t server = nullptr;
Settings chosen{};
std::atomic<int64_t> finished_at{0};

struct JsonDelete {
  void operator()(cJSON* j) const { cJSON_Delete(j); }
};
using Json = std::unique_ptr<cJSON, JsonDelete>;

esp_err_t fail(httpd_req_t* r, const char* status) {
  httpd_resp_set_status(r, status);
  return httpd_resp_sendstr(r, "");
}

esp_err_t send(httpd_req_t* r, const Json& j) {
  char* text = cJSON_PrintUnformatted(j.get());
  if (!text) return fail(r, "500 Internal Server Error");
  httpd_resp_set_type(r, "application/json");
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  const esp_err_t err = httpd_resp_sendstr(r, text);
  cJSON_free(text);
  return err;
}

// Null if the body is missing, too large or not a JSON object.
Json body(httpd_req_t* r) {
  if (r->content_len == 0 || r->content_len > kMaxBody) return nullptr;
  std::string text(r->content_len, '\0');
  for (size_t got = 0; got < text.size();) {
    const int n = httpd_req_recv(r, &text[got], text.size() - got);
    if (n <= 0) return nullptr;
    got += size_t(n);
  }
  Json j(cJSON_ParseWithLength(text.data(), text.size()));
  return cJSON_IsObject(j.get()) ? std::move(j) : nullptr;
}

const char* text_of(const Json& j, const char* name) {
  return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j.get(), name));
}

esp_err_t get_page(httpd_req_t* r) {
  httpd_resp_set_type(r, "text/html; charset=utf-8");
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  return httpd_resp_sendstr(r, kPage);
}

// Phones ask for a known page to find out if there is internet. The redirect opens our page.
esp_err_t redirect(httpd_req_t* r, httpd_err_code_t) {
  httpd_resp_set_status(r, "302 Found");
  httpd_resp_set_hdr(r, "Location", kAddress);
  return httpd_resp_sendstr(r, "Setup");  // iPhones ignore an empty answer
}

esp_err_t get_networks(httpd_req_t* r) {
  if (wifi_trial() == Trial::Connecting || esp_wifi_scan_start(nullptr, true) != ESP_OK)
    return fail(r, "503 Service Unavailable");
  uint16_t count = 0;
  esp_wifi_scan_get_ap_num(&count);
  count = std::min<uint16_t>(count, 40);
  std::vector<wifi_ap_record_t> found(count);
  if (esp_wifi_scan_get_ap_records(&count, found.data()) != ESP_OK) count = 0;
  esp_wifi_clear_ap_list();
  Json list(cJSON_CreateArray());
  std::vector<std::string> seen;  // sorted by strength, so the first of each name is the best
  for (uint16_t i = 0; i < count; ++i) {
    const std::string name(reinterpret_cast<const char*>(found[i].ssid));
    if (name.empty() || std::find(seen.begin(), seen.end(), name) != seen.end()) continue;
    seen.push_back(name);
    cJSON* n = cJSON_CreateObject();
    cJSON_AddStringToObject(n, "ssid", name.c_str());
    cJSON_AddBoolToObject(n, "secure", found[i].authmode != WIFI_AUTH_OPEN);
    cJSON_AddItemToArray(list.get(), n);
  }
  return send(r, list);
}

esp_err_t post_wifi(httpd_req_t* r) {
  const Json j = body(r);
  const char* ssid = text_of(j, "ssid");
  const char* password = text_of(j, "password");
  if (!ssid || !password || !wifi_try(ssid, password)) return fail(r, "400 Bad Request");
  return httpd_resp_sendstr(r, "{}");
}

esp_err_t get_wifi(httpd_req_t* r) {
  static const char* const kNames[] = {"none", "connecting", "ok", "wrong_password", "not_found"};
  Json j(cJSON_CreateObject());
  cJSON_AddStringToObject(j.get(), "state", kNames[size_t(wifi_trial())]);
  return send(r, j);
}

// The reply of a web address, or an empty text.
std::string download(const std::string& url) {
  std::string text;
  esp_http_client_config_t c = {};
  c.url = url.c_str();
  c.crt_bundle_attach = esp_crt_bundle_attach;
  c.timeout_ms = 10000;
  c.user_data = &text;
  c.event_handler = [](esp_http_client_event_t* e) {
    auto& out = *static_cast<std::string*>(e->user_data);
    if (e->event_id != HTTP_EVENT_ON_DATA) return ESP_OK;
    if (out.size() + size_t(e->data_len) > kMaxReply) return ESP_FAIL;
    out.append(static_cast<const char*>(e->data), size_t(e->data_len));
    return ESP_OK;
  };
  esp_http_client_handle_t h = esp_http_client_init(&c);
  if (!h) return "";
  const bool ok = esp_http_client_perform(h) == ESP_OK && esp_http_client_get_status_code(h) == 200;
  esp_http_client_cleanup(h);
  return ok && text.size() < kMaxReply ? text : "";
}

int hex(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  c = char(c | 0x20);
  return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}
std::string url_decode(std::string_view s) {
  std::string out;
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '%' && i + 2 < s.size() && hex(s[i + 1]) >= 0 && hex(s[i + 2]) >= 0) {
      out += char(hex(s[i + 1]) << 4 | hex(s[i + 2]));
      i += 2;
    } else {
      out += s[i] == '+' ? ' ' : s[i];
    }
  }
  return out;
}

// The phone has no internet on the temporary network, so the device asks for it.
esp_err_t get_cities(httpd_req_t* r) {
  char query[400], value[380];
  if (httpd_req_get_url_query_str(r, query, sizeof query) != ESP_OK ||
      httpd_query_key_value(query, "q", value, sizeof value) != ESP_OK)
    return fail(r, "400 Bad Request");
  const std::string reply = download("https://geocoding-api.open-meteo.com/v1/search?count=6&language=en&name=" +
                                     url_encode(url_decode(value)));
  const Json all(cJSON_ParseWithLength(reply.data(), reply.size()));
  if (!all) return fail(r, "502 Bad Gateway");
  Json list(cJSON_CreateArray());
  const cJSON* c;
  cJSON_ArrayForEach(c, cJSON_GetObjectItemCaseSensitive(all.get(), "results")) {
    cJSON* city = cJSON_CreateObject();
    for (const char* key : {"name", "admin1", "country", "latitude", "longitude"})
      if (const cJSON* v = cJSON_GetObjectItemCaseSensitive(c, key))
        cJSON_AddItemToObject(city, key, cJSON_Duplicate(v, false));
    cJSON_AddItemToArray(list.get(), city);
  }
  return send(r, list);
}

esp_err_t post_finish(httpd_req_t* r) {
  const Json j = body(r);
  const auto item = [&j](const char* name) { return cJSON_GetObjectItemCaseSensitive(j.get(), name); };
  const char* city = text_of(j, "city");
  const cJSON *lat = item("lat"), *lon = item("lon"), *f = item("fahrenheit"), *h24 = item("clock_24h");
  if (!city || !cJSON_IsNumber(lat) || !cJSON_IsNumber(lon) || !cJSON_IsBool(f) || !cJSON_IsBool(h24) ||
      !(std::fabs(lat->valuedouble) <= 90) || !(std::fabs(lon->valuedouble) <= 180))
    return fail(r, "400 Bad Request");
  if (finished_at == 0) {
    if (wifi_trial() != Trial::Ok || !wifi_keep()) return fail(r, "409 Conflict");
    size_t size = std::min(std::strlen(city), sizeof chosen.city - 1);
    while (size > 0 && size < std::strlen(city) && (city[size] & 0xC0) == 0x80) --size;  // no half letter
    chosen = {};
    std::memcpy(chosen.city, city, size);
    chosen.lat = lat->valuedouble;
    chosen.lon = lon->valuedouble;
    chosen.fahrenheit = cJSON_IsTrue(f);
    chosen.clock_24h = cJSON_IsTrue(h24);
    finished_at = esp_timer_get_time();
  }
  return httpd_resp_sendstr(r, "{}");
}

// The home network must not reach the setup page while both networks are up.
esp_err_t only_temporary_network(httpd_handle_t, int socket) {
  sockaddr_storage me = {};
  socklen_t size = sizeof me;
  if (getsockname(socket, reinterpret_cast<sockaddr*>(&me), &size) != 0) return ESP_FAIL;
  uint32_t address = 0;
  if (me.ss_family == AF_INET) address = reinterpret_cast<sockaddr_in*>(&me)->sin_addr.s_addr;
#if CONFIG_LWIP_IPV6
  if (me.ss_family == AF_INET6) {
    const in6_addr& a = reinterpret_cast<sockaddr_in6*>(&me)->sin6_addr;
    if (IN6_IS_ADDR_V4MAPPED(&a)) std::memcpy(&address, reinterpret_cast<const uint8_t*>(&a) + 12, 4);
  }
#endif
  return address == inet_addr("192.168.4.1") ? ESP_OK : ESP_FAIL;
}

std::string random_password() {
  constexpr char kLetters[] = "abcdefghjkmnpqrstuvwxyz23456789";  // without look-alikes
  constexpr uint32_t kCount = sizeof kLetters - 1, kFair = UINT32_MAX - UINT32_MAX % kCount;
  std::string p;
  while (p.size() < 10)
    if (const uint32_t v = esp_random(); v < kFair) p += kLetters[v % kCount];
  return p;
}

}  // namespace

SetupInfo portal_start() {
  uint8_t mac[6] = {};
  esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
  char name[16];
  std::snprintf(name, sizeof name, "Weather-%02X%02X", mac[4], mac[5]);
  wifi_prepare_setup();  // esp_random() is only truly random while the radio runs
  const SetupInfo info{name, random_password()};
  wifi_open_access_point(info.ssid, info.password);
  finished_at = 0;
  dns_start();

  httpd_config_t c = HTTPD_DEFAULT_CONFIG();
  c.core_id = 0;  // the other core draws
  c.stack_size = 10 * 1024;
  c.lru_purge_enable = true;  // phones open many connections
  c.max_uri_handlers = 8;
  c.open_fn = only_temporary_network;
  ESP_ERROR_CHECK(httpd_start(&server, &c));
  const httpd_uri_t routes[] = {{"/", HTTP_GET, get_page, nullptr},
                                {"/api/networks", HTTP_GET, get_networks, nullptr},
                                {"/api/wifi", HTTP_POST, post_wifi, nullptr},
                                {"/api/wifi", HTTP_GET, get_wifi, nullptr},
                                {"/api/cities", HTTP_GET, get_cities, nullptr},
                                {"/api/finish", HTTP_POST, post_finish, nullptr}};
  for (const auto& route : routes) ESP_ERROR_CHECK(httpd_register_uri_handler(server, &route));
  httpd_register_err_handler(server, HTTPD_404_NOT_FOUND, redirect);
  ESP_LOGI(kTag, "setup network %s is open", name);
  return info;
}

bool portal_finished(Settings& out) {
  if (!server || finished_at == 0 || esp_timer_get_time() - finished_at < kLastReplyUs) return false;
  httpd_stop(server);
  server = nullptr;
  dns_stop();
  wifi_close_access_point();
  std::memcpy(out.city, chosen.city, sizeof out.city);
  out.lat = chosen.lat;
  out.lon = chosen.lon;
  out.fahrenheit = chosen.fahrenheit;
  out.clock_24h = chosen.clock_24h;
  return true;
}

}  // namespace net
