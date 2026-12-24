#include "forecast.h"

#include <algorithm>
#include <cstdio>
#include <memory>

#include "cJSON.h"

Weather weather_from_wmo(int code) {
  if (code == 0 || code == 1) return Weather::Clear;
  if (code == 3) return Weather::Overcast;
  if (code == 45 || code == 48) return Weather::Fog;
  if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82)) return Weather::Rain;
  if ((code >= 71 && code <= 77) || code == 85 || code == 86) return Weather::Snow;
  if (code >= 95 && code <= 99) return Weather::Storm;
  return Weather::Cloudy;
}

namespace {

bool number(const cJSON* item, double& out) {
  if (!cJSON_IsNumber(item)) return false;
  out = item->valuedouble;
  return true;
}

// Walks several JSON arrays side by side. Indexing a cJSON array is slow because it is a list.
template <size_t N>
class Columns {
 public:
  Columns(const cJSON* parent, const char* const (&names)[N]) {
    for (size_t i = 0; i < N; ++i) {
      const cJSON* a = cJSON_GetObjectItemCaseSensitive(parent, names[i]);
      const int n = cJSON_IsArray(a) ? cJSON_GetArraySize(a) : -1;
      if (i == 0) size_ = n;
      if (n != size_ || n <= 0) size_ = -1;
      item_[i] = a ? a->child : nullptr;
      if (size_ < 0) return;
    }
  }
  int size() const { return size_; }
  void next() {
    for (auto& i : item_) i = i->next;
  }
  const cJSON* operator[](size_t i) const { return item_[i]; }

 private:
  int size_ = -1;
  const cJSON* item_[N] = {};
};

uint8_t percent(const cJSON* item) {
  double v = 0;
  number(item, v);
  return uint8_t(std::clamp(v, 0.0, 100.0));
}

Weather weather(const cJSON* item) {
  double v = -1;
  number(item, v);
  return weather_from_wmo(int(v));
}

}  // namespace

bool parse_forecast(std::string_view json, int64_t fetched_at, Forecast& out) {
  std::unique_ptr<cJSON, void (*)(cJSON*)> root(cJSON_ParseWithLength(json.data(), json.size()),
                                                cJSON_Delete);
  if (!root) return false;
  const auto get = [](const cJSON* o, const char* k) { return cJSON_GetObjectItemCaseSensitive(o, k); };

  // Too large for a small task stack, so it lives on the heap.
  auto f = std::make_unique<Forecast>();
  *f = {};
  f->fetched_at = fetched_at;
  double offset, t, temp, wind = 0;
  if (!number(get(root.get(), "utc_offset_seconds"), offset)) return false;
  f->utc_offset_s = int32_t(offset);

  const cJSON* cur = get(root.get(), "current");
  if (!number(get(cur, "time"), t) || !number(get(cur, "temperature_2m"), temp)) return false;
  number(get(cur, "wind_speed_10m"), wind);
  f->current = {int64_t(t), float(temp), float(wind), 0, weather(get(cur, "weather_code"))};

  Columns<5> h(get(root.get(), "hourly"), {"time", "temperature_2m", "wind_speed_10m",
                                           "precipitation_probability", "weather_code"});
  for (int i = 0; i < std::min(h.size(), int(f->hours.size())); ++i, h.next()) {
    if (!number(h[0], t) || !number(h[1], temp)) break;
    wind = 0;
    number(h[2], wind);
    f->hours[f->hour_count++] = {int64_t(t), float(temp), float(wind), percent(h[3]), weather(h[4])};
  }
  Columns<5> d(get(root.get(), "daily"), {"time", "temperature_2m_max", "temperature_2m_min",
                                          "precipitation_probability_max", "weather_code"});
  for (int i = 0; i < std::min(d.size(), int(f->days.size())); ++i, d.next()) {
    double lo;
    if (!number(d[0], t) || !number(d[1], temp) || !number(d[2], lo)) break;
    f->days[f->day_count++] = {int64_t(t), float(temp), float(lo), percent(d[3]), weather(d[4])};
  }
  if (f->hour_count == 0 || f->day_count == 0) return false;
  out = *f;
  return true;
}

std::optional<Hour> forecast_at(const Forecast& f, int64_t t) {
  if (f.hour_count == 0 || t < f.hours[0].t || t > f.hours[f.hour_count - 1].t) return {};
  const auto end = f.hours.begin() + f.hour_count;
  const auto after = std::upper_bound(f.hours.begin(), end, t,
                                      [](int64_t v, const Hour& h) { return v < h.t; });
  Hour r = *(after - 1);
  if (after != end) {
    const float k = float(t - r.t) / float(after->t - r.t);
    r.temp_c += (after->temp_c - r.temp_c) * k;
    r.wind_kmh += (after->wind_kmh - r.wind_kmh) * k;
  }
  r.t = t;
  return r;
}

std::optional<Hour> forecast_now(const Forecast& f, int64_t t) {
  if (f.hour_count && t >= f.current.t && t - f.current.t <= 3600) {
    Hour now = f.current;
    if (auto h = forecast_at(f, t)) now.rain_pct = h->rain_pct;
    return now;
  }
  return forecast_at(f, t);
}

std::string forecast_url(double lat, double lon) {
  char place[64];
  std::snprintf(place, sizeof place, "latitude=%.2f&longitude=%.2f", lat, lon);
  return std::string("https://api.open-meteo.com/v1/forecast?") + place +
         "&current=temperature_2m,weather_code,wind_speed_10m"
         "&hourly=temperature_2m,weather_code,precipitation_probability,wind_speed_10m"
         "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max"
         "&forecast_days=7&timezone=auto&timeformat=unixtime";
}
