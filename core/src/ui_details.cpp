#include "ui_details.h"

#include <algorithm>
#include <cmath>

#include "astro.h"
#include "calendar.h"
#include "icons.h"
#include "policy.h"
#include "scene.h"
#include "text_escape.h"

LV_FONT_DECLARE(font_urbanist_26)
LV_FONT_DECLARE(font_urbanist_32)

namespace {

constexpr int kSize = 480, kMiddle = kSize / 2;
constexpr uint32_t kQuiet = 0xb9c6e4, kRain = 0x8fd3ff, kSun = 0xffc53d;
constexpr float kShadeStrength = .7f;
constexpr uint32_t kFadeInMs = 200;
constexpr int kColumn = 96, kHours = 24;  // five columns fill the screen
constexpr int kHourIconY = 178, kDayRow = 60, kFirstDay = 30;
constexpr int64_t kDaySeconds = 86400;

int64_t local_day(int64_t utc, int32_t offset) {
  const int64_t t = utc + offset;
  return t >= 0 ? t / kDaySeconds : (t - kDaySeconds + 1) / kDaySeconds;
}

std::string date(int64_t utc, int32_t offset) {  // such as "24 Jan"
  static const char* const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  const DateTime d = to_date_time(utc + offset);
  return std::to_string(d.day) + " " + kMonths[d.month - 1];
}

const char* weekday(int64_t day) {  // day 0 was a Thursday
  static const char* const kNames[] = {"Thursday", "Friday", "Saturday", "Sunday", "Monday", "Tuesday", "Wednesday"};
  return kNames[size_t(day % 7)];
}

constexpr int kCityLine = 334, kLinkLine = 368;  // in the settings

// Urbanist does not have these letters.
std::string city_text(std::string city) {
  constexpr std::pair<const char*, char> kPlain[] = {{"Ł", 'L'}, {"ł", 'l'}, {"Đ", 'D'}, {"đ", 'd'},
                                                     {"Ħ", 'H'}, {"ħ", 'h'}, {"ģ", 'g'}};
  for (const auto& [letter, plain] : kPlain)
    for (size_t at; (at = city.find(letter)) != std::string::npos;) city.replace(at, 2, 1, plain);
  return city;
}

const char* link_text(Link link) {
  switch (link) {
    case Link::Connecting: return "Connecting";
    case Link::Online: return "Connected";
    case Link::Offline: break;
  }
  return "No connection";
}

void color(lv_obj_t* label, uint32_t hex) { lv_obj_set_style_text_color(label, lv_color_hex(hex), 0); }

}  // namespace

Details::Details(lv_obj_t* root, UiActions actions) : root_(root), actions_(std::move(actions)) {}
float Details::shade() const {
  return screen_ == Screen::Home ? 0 : kShadeStrength * std::min(float(ms_ - opened_) / kFadeInMs, 1.f);
}

Details::~Details() {
  if (layer_) lv_obj_delete(layer_);
}

void Details::update(Screen screen, const AppState& s, int64_t utc, uint32_t ms) {
  ms_ = ms;
  const bool opened = screen != screen_;
  if (opened) opened_ = ms;
  screen_ = screen;
  // Settings stay the same objects while they are open, or a moving slider would lose the finger.
  const bool live = screen != Screen::Settings && screen != Screen::Setup;
  const Key key{screen, live ? s.forecast : nullptr, live && s.forecast ? s.forecast->fetched_at : 0,
                live ? utc / 60 : 0, live && s.settings.fahrenheit, live && s.settings.clock_24h, s.time_valid,
                screen == Screen::Setup && s.setup.phone_connected};
  if (key != key_) {
    const int scrolled = !opened && scroller_ ? lv_obj_get_scroll_x(scroller_) : 0;
    if (layer_) lv_obj_delete(layer_);
    layer_ = scroller_ = percent_ = setup_ = city_ = link_ = nullptr;
    icons_.clear();
    key_ = key;
    if (screen != Screen::Home) build(s, utc);
    if (scroller_ && scrolled) {
      lv_obj_update_layout(scroller_);
      lv_obj_scroll_to_x(scroller_, scrolled, LV_ANIM_OFF);
    }
  }
  if (screen == Screen::Settings) {
    if (const auto city = city_text(s.settings.city); city != lv_label_get_text(city_)) put(city_, city, kMiddle, kCityLine, LV_ALIGN_TOP_MID);
    if (link_text(s.link) != std::string(lv_label_get_text(link_))) put(link_, link_text(s.link), kMiddle, kLinkLine, LV_ALIGN_TOP_MID);
  }
}

void Details::build(const AppState& s, int64_t utc) {
  layer_ = make_layer(root_);
  over_scene_ = s.time_valid;
  southern_ = s.settings.lat < 0;
  if (!over_scene_) {  // LVGL paints a plain background, so it must also paint what comes next
    lv_obj_set_style_bg_color(layer_, lv_color_make(kSceneShade.r, kSceneShade.g, kSceneShade.b), 0);
    lv_obj_set_style_bg_opa(layer_, LV_OPA_COVER, 0);
  }
  lv_obj_add_event_cb(layer_, draw, LV_EVENT_DRAW_MAIN, this);
  switch (screen_) {
    case Screen::Home: break;
    case Screen::SunMoon: build_sun_moon(s, utc); break;
    case Screen::Hourly: build_hourly(s, utc); break;
    case Screen::Week: build_week(s, utc); break;
    case Screen::Settings: build_settings(s); break;
    case Screen::Setup: build_setup(s.setup); break;
  }
}

// Draws into the strip at once, before the text, which LVGL draws later from a second thread.
// Nothing that LVGL draws may therefore lie below this layer. The scene is drawn at once too.
void Details::draw(lv_event_t* e) {
  const auto& d = *static_cast<const Details*>(lv_event_get_user_data(e));
  if (!d.over_scene_) return;
  const lv_layer_t* layer = lv_event_get_layer(e);
  Canvas c(reinterpret_cast<uint16_t*>(layer->draw_buf->data), kSize, lv_area_get_height(&layer->buf_area),
           layer->buf_area.y1);
  if (d.screen_ == Screen::SunMoon) {
    c.circle(kMiddle, 122, 70, rgb(0x34456f));  // solid, or the sun of the scene shines through
    c.moon(kMiddle, 122, 70, d.moon_, d.southern_, rgb(0xfff3cf), 0);
  }
  const float left = d.scroller_ ? float(lv_obj_get_scroll_x(d.scroller_)) : 0;
  for (const Icon& i : d.icons_) {
    const float x = i.x - left;
    if (x > -40 && x < kSize + 40) draw_icon(c, i.weather, i.day, i.moon, d.southern_, x, i.y, 1.2f);
  }
}

lv_obj_t* Details::text(const lv_font_t& font, const std::string& t, int x, int baseline, lv_align_t align) {
  lv_obj_t* label = make_label(layer_, font);
  put(label, t, x, baseline, align);
  return label;
}

void Details::message_no_forecast() {
  lv_obj_t* label = make_label(layer_, font_urbanist_32);
  lv_label_set_text(label, "No forecast yet. It appears after the device connects.");
  lv_obj_set_width(label, 360);
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_center(label);
}

void Details::build_sun_moon(const AppState& s, int64_t utc) {
  const Settings& set = s.settings;
  const int32_t offset = s.forecast ? s.forecast->utc_offset_s : 0;
  moon_ = astro::moon_phase(utc);
  const auto line = [&](const lv_font_t& font, const std::string& t, int baseline) {
    return text(font, t, kMiddle, baseline, LV_ALIGN_TOP_MID);
  };
  line(font_urbanist_32, astro::phase_name(moon_), 240);
  const long lit = std::lround(astro::moon_illumination(moon_) * 100);
  color(line(font_urbanist_26, "Illumination " + std::to_string(lit) + "%", 276), kQuiet);
  const astro::SunTimes sun = astro::sun_times(utc, set.lat, set.lon, offset);
  if (sun.polar_day || sun.polar_night) {
    line(font_urbanist_32, sun.polar_day ? "The sun does not set today" : "The sun does not rise today", 352);
  } else {
    line(font_urbanist_32, "Sunrise " + format_time(sun.rise, offset, set.clock_24h), 336);
    line(font_urbanist_32, "Sunset " + format_time(sun.set, offset, set.clock_24h), 376);
  }
  color(line(font_urbanist_26, "Next full moon " + date(astro::next_full_moon(utc), offset), 430), kQuiet);
}

void Details::build_hourly(const AppState& s, int64_t utc) {
  const Settings& set = s.settings;
  std::vector<Hour> hours;
  if (s.forecast)
    for (int i = 0; i < s.forecast->hour_count && hours.size() < kHours; ++i)
      if (const Hour& h = s.forecast->hours[size_t(i)]; h.t + 3600 > utc) hours.push_back(h);
  if (hours.empty()) return message_no_forecast();

  scroller_ = make_layer(layer_);
  lv_obj_set_clickable(scroller_, true);
  lv_obj_set_scrollable(scroller_, true);
  lv_obj_set_scroll_dir(scroller_, LV_DIR_HOR);
  lv_obj_set_scroll_snap_x(scroller_, LV_SCROLL_SNAP_START);
  lv_obj_set_scrollbar_mode(scroller_, LV_SCROLLBAR_MODE_OFF);
  const int32_t offset = s.forecast->utc_offset_s;
  for (size_t i = 0; i < hours.size(); ++i) {
    const Hour& h = hours[i];
    lv_obj_t* column = make_layer(scroller_);
    lv_obj_set_size(column, kColumn, kSize);
    lv_obj_set_pos(column, int(i) * kColumn, 0);
    lv_obj_set_snappable(column, true);
    const auto row = [&](const lv_font_t& font, const std::string& t, int baseline) {
      lv_obj_t* label = make_label(column, font);
      lv_label_set_text(label, t.c_str());
      lv_obj_align(label, LV_ALIGN_TOP_MID, 0, baseline - (lv_font_get_line_height(&font) - font.base_line));
      return label;
    };
    row(font_urbanist_26, format_hour(h.t, offset, set.clock_24h), 122);
    row(font_urbanist_32, format_temp(h.temp_c, set.fahrenheit), 262);
    color(row(font_urbanist_26, std::to_string(h.rain_pct) + "%", 316), kRain);
    row(font_urbanist_26, std::to_string(std::lround(set.fahrenheit ? h.wind_kmh * .621371f : h.wind_kmh)), 362);
    icons_.push_back({h.weather, astro::sky_state(h.t, set.lat, set.lon, offset).is_day, astro::moon_phase(h.t),
                      (float(i) + .5f) * kColumn, float(kHourIconY)});
  }
  color(text(font_urbanist_26, "Rain", 150, 424, LV_ALIGN_TOP_MID), kRain);
  text(font_urbanist_26, set.fahrenheit ? "Wind mph" : "Wind km/h", 285, 424, LV_ALIGN_TOP_MID);
}

void Details::build_week(const AppState& s, int64_t utc) {
  int row = 0;
  for (int i = 0; s.forecast && i < s.forecast->day_count; ++i) {
    const Day& d = s.forecast->days[size_t(i)];
    // Noon is on the right date, even if the clock changes in that week.
    const int64_t day = local_day(d.t + kDaySeconds / 2, s.forecast->utc_offset_s);
    const int64_t today = local_day(utc, s.forecast->utc_offset_s);
    if (day < today) continue;
    const int y = kFirstDay + row++ * kDayRow, baseline = y + 41;
    text(font_urbanist_32, day == today ? "Today" : weekday(day), 48, baseline, LV_ALIGN_TOP_LEFT);
    text(font_urbanist_32, format_temp(d.hi_c, s.settings.fahrenheit), 352, baseline, LV_ALIGN_TOP_RIGHT);
    color(text(font_urbanist_32, format_temp(d.lo_c, s.settings.fahrenheit), 442, baseline, LV_ALIGN_TOP_RIGHT), kQuiet);
    icons_.push_back({d.weather, true, 0, 254, float(y + 30)});
  }
  if (row == 0) message_no_forecast();
}

void Details::build_settings(const AppState& s) {
  confirm_ = false;
  text(font_urbanist_32, "Settings", kMiddle, 74, LV_ALIGN_TOP_MID);
  text(font_urbanist_26, "Brightness", 60, 134, LV_ALIGN_TOP_LEFT);
  percent_ = text(font_urbanist_26, std::to_string(s.settings.brightness) + "%", 420, 134, LV_ALIGN_TOP_RIGHT);

  lv_obj_t* slider = lv_slider_create(layer_);
  lv_obj_remove_style_all(slider);
  lv_obj_set_size(slider, 340, 16);
  lv_obj_set_pos(slider, 70, 164);
  lv_obj_set_ext_click_area(slider, 24);
  for (const auto part : {LV_PART_MAIN, LV_PART_INDICATOR, LV_PART_KNOB}) {
    lv_obj_set_style_radius(slider, LV_RADIUS_CIRCLE, part);
    lv_obj_set_style_bg_opa(slider, part == LV_PART_MAIN ? LV_OPA_30 : LV_OPA_COVER, part);
    lv_obj_set_style_bg_color(slider, part == LV_PART_INDICATOR ? lv_color_hex(kSun) : lv_color_white(), part);
  }
  lv_obj_set_style_pad_all(slider, 12, LV_PART_KNOB);
  lv_slider_set_range(slider, 10, 100);
  lv_slider_set_value(slider, s.settings.brightness, LV_ANIM_OFF);
  lv_obj_set_event_bubble(slider, true);
  lv_obj_add_event_cb(slider, [](lv_event_t* e) {
    auto& d = *static_cast<Details*>(lv_event_get_user_data(e));
    const int value = lv_slider_get_value(lv_event_get_target_obj(e));
    put(d.percent_, std::to_string(value) + "%", 420, 134, LV_ALIGN_TOP_RIGHT);
    if (d.actions_.set_brightness) d.actions_.set_brightness(uint8_t(value));
  }, LV_EVENT_VALUE_CHANGED, this);

  lv_obj_t* button = lv_obj_create(layer_);
  lv_obj_remove_style_all(button);
  lv_obj_set_size(button, 340, 72);
  lv_obj_set_pos(button, 70, 214);
  lv_obj_set_scrollable(button, false);
  lv_obj_set_style_radius(button, 20, 0);
  lv_obj_set_style_bg_color(button, lv_color_white(), 0);
  lv_obj_set_style_bg_opa(button, LV_OPA_20, 0);
  lv_obj_set_style_bg_opa(button, LV_OPA_40, LV_STATE_PRESSED);
  lv_obj_set_event_bubble(button, true);
  setup_ = make_label(button, font_urbanist_26);
  lv_label_set_text(setup_, "Set up again");
  lv_obj_center(setup_);
  lv_obj_add_event_cb(button, [](lv_event_t* e) {
    auto& d = *static_cast<Details*>(lv_event_get_user_data(e));
    if (d.confirm_ && d.actions_.start_setup) d.actions_.start_setup();
    d.confirm_ = !d.confirm_;
    lv_label_set_text(d.setup_, d.confirm_ ? "Tap again to confirm" : "Set up again");
  }, LV_EVENT_SHORT_CLICKED, this);

  city_ = text(font_urbanist_26, city_text(s.settings.city), kMiddle, kCityLine, LV_ALIGN_TOP_MID);
  link_ = text(font_urbanist_26, link_text(s.link), kMiddle, kLinkLine, LV_ALIGN_TOP_MID);
  color(link_, kQuiet);
  color(text(font_urbanist_26, "Weather data by Open-Meteo.com", kMiddle, 410, LV_ALIGN_TOP_MID), kQuiet);
  color(text(font_urbanist_26, std::string("Version ") + s.version, kMiddle, 444, LV_ALIGN_TOP_MID), kQuiet);
}

void Details::build_setup(const SetupNetwork& n) {
  const auto line = [&](const lv_font_t& font, const std::string& t, int baseline) {
    return text(font, t, kMiddle, baseline, LV_ALIGN_TOP_MID);
  };
  if (n.phone_connected) {
    line(font_urbanist_32, "Continue on your phone", 200);
    color(line(font_urbanist_26, "If no page opens, go to", 270), kQuiet);
    line(font_urbanist_32, "192.168.4.1", 316);
    return;
  }
  line(font_urbanist_32, "Scan with your phone", 72);
  constexpr int kCode = 232, kBorder = 16;  // phones need the white border
  lv_obj_t* paper = make_layer(layer_);
  lv_obj_set_size(paper, kCode + 2 * kBorder, kCode + 2 * kBorder);
  lv_obj_set_pos(paper, kMiddle - kCode / 2 - kBorder, 96);
  lv_obj_set_style_bg_color(paper, lv_color_white(), 0);
  lv_obj_set_style_bg_opa(paper, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(paper, 16, 0);
  lv_obj_t* code = lv_qrcode_create(paper);
  lv_qrcode_set_size(code, kCode);
  const std::string data = wifi_qr(n.ssid, n.password);
  lv_qrcode_update(code, data.data(), uint32_t(data.size()));
  lv_obj_center(code);
  line(font_urbanist_26, n.ssid, 400);
  color(line(font_urbanist_26, "Password", 436), kQuiet);
  lv_obj_set_x(lv_obj_get_child(layer_, -1), -80);
  lv_obj_set_x(line(font_urbanist_26, n.password, 436), 66);
}
