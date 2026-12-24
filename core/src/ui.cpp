#include "ui.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <tuple>

#include "icons.h"
#include "policy.h"
#include "scene_view.h"

LV_FONT_DECLARE(font_urbanist_26)
LV_FONT_DECLARE(font_urbanist_32)
LV_FONT_DECLARE(font_urbanist_128)

namespace {

constexpr int kLeft = 30, kRight = 448, kGap = 12;
constexpr int kClockLine = 64, kTempLine = 136, kBelowTemp = 176, kHourLine = 460;
constexpr int kTempRoom = 230, kMaxArcShift = 40;  // a wider temperature pushes the sun aside
constexpr uint32_t kFadeMs = 2000;

lv_obj_t* make_label(lv_obj_t* parent, const lv_font_t& font) {
  lv_obj_t* label = lv_label_create(parent);
  lv_obj_set_style_text_font(label, &font, 0);
  lv_obj_set_style_text_color(label, lv_color_white(), 0);
  return label;
}

// Shows `text` with its baseline at y. x is the left end, the center or the right end.
void put(lv_obj_t* label, const std::string& text, int x, int baseline, lv_align_t align) {
  const lv_font_t* font = lv_obj_get_style_text_font(label, LV_PART_MAIN);
  const int origin = align == LV_ALIGN_TOP_RIGHT ? Scene::kSize : align == LV_ALIGN_TOP_MID ? Scene::kSize / 2 : 0;
  lv_label_set_text(label, text.c_str());
  lv_obj_align(label, align, x - origin, baseline - (lv_font_get_line_height(font) - font->base_line));
  lv_obj_set_hidden(label, text.empty());
}

int width_of(lv_obj_t* label) {
  lv_obj_update_layout(label);
  return lv_obj_get_width(label);
}

const char* missing_forecast_text(Link link) {
  switch (link) {
    case Link::Connecting: return "Connecting";
    case Link::Online: return "Getting the forecast";
    case Link::Offline: break;
  }
  return "No connection";
}

}  // namespace

struct Ui::Home {
  struct Later {  // an hour ahead of now, marked on the hill
    lv_obj_t *temp, *time;
    bool shown;
    float x, y;
    Weather weather;
    bool day;
    double moon;
  };
  using Key = std::tuple<int64_t, const Forecast*, int64_t, bool, Link, bool, uint8_t, bool, bool>;

  Scene scene;
  Hill hill;
  lv_obj_t *root, *view, *text, *clock, *temp, *age, *now, *message;
  std::array<Later, 3> later{};
  Key key{};
  bool drawn = false, has_weather = false;
  Weather weather = Weather::Clear, previous = Weather::Clear;
  uint32_t fade_start = 0;
  astro::SkyState sky{};
  double moon = 0;
  bool southern = false, on_battery = false;
  int battery_pct = 0;
  float arc_shift = 0;
  int text_right = 0, text_bottom = 0;
  Point shift{};

  explicit Home(lv_obj_t* parent) {
    root = layer(parent);
    lv_obj_set_style_bg_color(root, lv_color_hex(0x0b1230), 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
    view = scene_view_create(root, &scene);
    text = layer(root);
    // Draws into the strip at once, so it must come before the labels, which LVGL draws later.
    lv_obj_add_event_cb(text, draw_symbols, LV_EVENT_DRAW_MAIN, this);
    clock = make_label(text, font_urbanist_32);
    temp = make_label(text, font_urbanist_128);
    age = make_label(text, font_urbanist_26);
    now = make_label(text, font_urbanist_26);
    for (Later& l : later) {
      l.temp = make_label(text, font_urbanist_32);
      l.time = make_label(text, font_urbanist_26);
    }
    message = make_label(root, font_urbanist_32);
  }
  ~Home() { lv_obj_delete(root); }

  static lv_obj_t* layer(lv_obj_t* parent) {
    lv_obj_t* o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, Scene::kSize, Scene::kSize);
    lv_obj_set_scrollable(o, false);
    lv_obj_set_clickable(o, false);
    return o;
  }

  void update(const AppState& s, int64_t utc, uint32_t ms) {
    const Key k{utc, s.forecast, s.forecast ? s.forecast->fetched_at : 0, s.time_valid, s.link,
                s.on_battery, s.battery_pct, s.settings.fahrenheit, s.settings.clock_24h};
    if (!drawn || k != key) refresh(s, utc, ms);
    key = k;
    drawn = true;
    if (!s.time_valid) return;

    const uint32_t fading = ms - fade_start;
    if (fading >= kFadeMs) previous = weather;
    const float fade = previous == weather ? 1.f : float(fading) / kFadeMs;
    scene.prepare({sky, moon, southern, weather, previous, fade, ms, &hill, arc_shift, text_right, text_bottom});
    lv_obj_invalidate(view);
  }

  void refresh(const AppState& s, int64_t utc, uint32_t ms) {
    lv_obj_set_hidden(view, !s.time_valid);
    lv_obj_set_hidden(text, !s.time_valid);
    if (!s.time_valid) {
      put(message, "Getting the time", Scene::kSize / 2, 250, LV_ALIGN_TOP_MID);
      return;
    }
    const Settings& set = s.settings;
    const int32_t offset = s.forecast ? s.forecast->utc_offset_s : 0;
    const auto current = s.forecast ? forecast_now(*s.forecast, utc) : std::nullopt;

    sky = astro::sky_state(utc, set.lat, set.lon, offset);
    moon = astro::moon_phase(utc);
    southern = set.lat < 0;
    hill = Hill::build(current ? s.forecast : nullptr, utc);
    set_weather(current ? current->weather : Weather::Clear, ms);
    on_battery = s.on_battery;
    battery_pct = s.battery_pct;
    shift = text_shift(utc);
    lv_obj_set_pos(text, int(shift.x), int(shift.y));

    put(temp, current ? format_temp(current->temp_c, set.fahrenheit) : "--", kLeft, kTempLine, LV_ALIGN_TOP_LEFT);
    const int wide = width_of(temp);
    arc_shift = float(std::clamp(wide - kTempRoom, 0, kMaxArcShift));
    put(clock, format_time(utc, offset, set.clock_24h), kRight, kClockLine, LV_ALIGN_TOP_RIGHT);
    if (kLeft + wide + kGap > kRight - width_of(clock))
      put(clock, lv_label_get_text(clock), kRight, kBelowTemp, LV_ALIGN_TOP_RIGHT);
    const std::string old = current ? age_label(s.forecast->fetched_at, utc) : "";
    put(age, old, kLeft + 4, kBelowTemp, LV_ALIGN_TOP_LEFT);
    text_right = std::max(kLeft + wide, old.empty() ? 0 : kLeft + 4 + width_of(age));
    text_bottom = old.empty() ? kTempLine : kBelowTemp + 6;
    put(message, current ? "" : missing_forecast_text(s.link), Scene::kSize / 2, 440, LV_ALIGN_TOP_MID);
    put(now, current ? "Now" : "", int(Hill::kNowX), kHourLine, LV_ALIGN_TOP_MID);
    for (size_t i = 0; i < later.size(); ++i)
      place(later[i], current ? s.forecast : nullptr, set, utc, int(i + 1) * 3);
  }

  void place(Later& l, const Forecast* f, const Settings& set, int64_t utc, int hours) {
    // Labels name full hours, so the value is the one at that hour, not at some minutes past it.
    const int64_t t = (utc + hours * 3600 + 1800) / 3600 * 3600;
    const auto hour = f ? forecast_at(*f, t) : std::nullopt;
    l.shown = hour.has_value();
    l.x = Hill::kNowX + hours * Hill::kPxPerHour;
    l.y = hill.y(l.x);
    if (hour) {
      l.weather = hour->weather;
      l.day = astro::sky_state(t, set.lat, set.lon, f->utc_offset_s).is_day;
      l.moon = astro::moon_phase(t);
    }
    put(l.temp, hour ? format_temp(hour->temp_c, set.fahrenheit) : "", int(l.x) + 4, int(l.y) + 38, LV_ALIGN_TOP_MID);
    put(l.time, hour ? format_hour(t, f->utc_offset_s, set.clock_24h) : "", int(l.x), kHourLine, LV_ALIGN_TOP_MID);
  }

  void set_weather(Weather w, uint32_t ms) {
    if (!has_weather) previous = weather = w;
    has_weather = true;
    if (w == weather) return;
    previous = weather;
    weather = w;
    fade_start = ms;
  }

  static void draw_symbols(lv_event_t* e) {
    const auto& h = *static_cast<const Home*>(lv_event_get_user_data(e));
    const lv_layer_t* layer = lv_event_get_layer(e);
    Canvas c(reinterpret_cast<uint16_t*>(layer->draw_buf->data), Scene::kSize,
             lv_area_get_height(&layer->buf_area), layer->buf_area.y1);
    for (const Later& l : h.later)
      if (l.shown) draw_icon(c, l.weather, l.day, l.moon, h.southern, l.x + h.shift.x, l.y - 30 + h.shift.y, 1.2f);
    if (h.on_battery) draw_battery(c, 410 + h.shift.x, 78 + h.shift.y, h.battery_pct);
  }

  static void draw_battery(Canvas& c, float x, float y, int pct) {
    constexpr float kW = 32, kH = 18;
    constexpr Rgb kWhite = rgb(0xffffff);
    const Point corner[] = {{x, y}, {x + kW, y}, {x + kW, y + kH}, {x, y + kH}};
    for (int i = 0; i < 4; ++i) c.line(corner[i], corner[(i + 1) % 4], 2.5f, kWhite);
    c.line({x + kW + 4, y + 6}, {x + kW + 4, y + kH - 6}, 3, kWhite);
    const float full = (kW - 8) * float(std::clamp(pct, 0, 100)) / 100;
    const Rgb level = pct <= 20 ? rgb(0xffb04a) : kWhite;
    const Point bar[] = {{x + 4, y + 4}, {x + 4 + full, y + 4}, {x + 4 + full, y + kH - 4}, {x + 4, y + kH - 4}};
    c.polygon(bar, 4, level);
  }
};

Ui::Ui(lv_obj_t* root) : home_(std::make_unique<Home>(root)) {}
Ui::~Ui() = default;
void Ui::update(const AppState& s, int64_t utc, uint32_t anim_ms) { home_->update(s, utc, anim_ms); }
