#include "ui.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <tuple>

#include "day_player.h"
#include "icons.h"
#include "policy.h"
#include "scene_view.h"
#include "sound_sign.h"
#include "ui_details.h"

LV_FONT_DECLARE(font_urbanist_26)
LV_FONT_DECLARE(font_urbanist_32)
LV_FONT_DECLARE(font_urbanist_128)

namespace {

constexpr int kLeft = 30, kRight = 448, kGap = 12;
constexpr int kDateLine = 47, kClockLine = 81, kTempLine = 136, kBelowTemp = 176, kHourLine = 455;
constexpr int kBatteryRoom = 48;  // the sign and the gap before the date
constexpr int kStripTop = 411;  // behind the hours
constexpr int kTempRoom = 230, kMaxArcShift = 40;  // a wider temperature pushes the sun aside
constexpr uint32_t kFadeMs = 2000, kPlayFadeMs = 400;  // a played hour takes 625 ms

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

lv_obj_t* make_label(lv_obj_t* parent, const lv_font_t& font) {
  lv_obj_t* label = lv_label_create(parent);
  lv_obj_set_style_text_font(label, &font, 0);
  lv_obj_set_style_text_color(label, lv_color_white(), 0);
  return label;
}

void put(lv_obj_t* label, const std::string& text, int x, int baseline, lv_align_t align) {
  const lv_font_t* font = lv_obj_get_style_text_font(label, LV_PART_MAIN);
  const int origin = align == LV_ALIGN_TOP_RIGHT ? Scene::kSize : align == LV_ALIGN_TOP_MID ? Scene::kSize / 2 : 0;
  lv_label_set_text(label, text.c_str());
  lv_obj_align(label, align, x - origin, baseline - (lv_font_get_line_height(font) - font->base_line));
  lv_obj_set_hidden(label, text.empty());
}

lv_obj_t* make_layer(lv_obj_t* parent) {
  lv_obj_t* o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  lv_obj_set_size(o, Scene::kSize, Scene::kSize);
  lv_obj_set_scrollable(o, false);
  lv_obj_set_clickable(o, false);
  lv_obj_set_event_bubble(o, true);
  return o;
}

struct Ui::Home {
  struct Later {  // an hour ahead of now, marked on the hill
    lv_obj_t *temp, *time;
    bool shown;
    float x, y;
    Weather weather;
    bool day;
    double moon;
    std::tuple<int64_t, double, double, int32_t> seen;  // what `day` and `moon` were calculated for
  };
  using Key = std::tuple<int64_t, const Forecast*, int64_t, bool, Link, bool, uint8_t, bool, bool, bool, bool>;

  Scene scene;
  Hill hill;
  lv_obj_t *root, *view, *text, *date, *clock, *temp, *age, *now, *message;
  std::array<Later, 3> later{};
  Key key{};
  bool drawn = false, has_weather = false;
  Weather weather = Weather::Clear, previous = Weather::Clear;
  uint32_t fade_start = 0, fade_ms = kFadeMs;
  astro::SkyState sky{};
  astro::SkyClock sky_clock;
  double moon = 0;
  bool southern = false, on_battery = false;
  int battery_pct = 0;
  float arc_shift = 0;
  int text_right = 0, text_bottom = 0;
  Point battery{};
  Point shift{};

  explicit Home(lv_obj_t* parent) {
    root = make_layer(parent);
    lv_obj_set_clickable(root, true);
    lv_obj_set_style_bg_color(root, lv_color_hex(0x0b1230), 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
    view = scene_view_create(root, &scene);
    text = make_layer(root);
    // Draws into the strip at once, so it must come before the labels, which LVGL draws later.
    lv_obj_add_event_cb(text, draw_symbols, LV_EVENT_DRAW_MAIN, this);
    date = make_label(text, font_urbanist_26);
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

  // `alone` is false while another screen uses the landscape. The text then makes room.
  // `playing` means that `utc` runs through the next day.
  void update(const AppState& s, int64_t utc, uint32_t ms, bool alone, float shade, bool playing) {
    const Key k{utc, s.forecast, s.forecast ? s.forecast->fetched_at : 0, s.time_valid, s.link,
                s.on_battery, s.battery_pct, s.settings.fahrenheit, s.settings.clock_24h, alone, playing};
    if (!drawn || k != key) {
      refresh(s, utc, ms, playing);
      if (!alone) lv_obj_set_hidden(text, true);
      if (!alone) lv_obj_set_hidden(message, true);
    }
    key = k;
    drawn = true;
    if (!s.time_valid) return;

    const uint32_t fading = ms - fade_start;
    if (fading >= fade_ms) previous = weather;
    const float fade = previous == weather ? 1.f : float(fading) / float(fade_ms);
    scene.prepare({sky, moon, southern, weather, previous, fade, ms, &hill, arc_shift, text_right, text_bottom, shade,
                   playing});
    lv_obj_invalidate(view);
  }

  void refresh(const AppState& s, int64_t utc, uint32_t ms, bool playing) {
    lv_obj_set_hidden(view, !s.time_valid);
    lv_obj_set_hidden(text, !s.time_valid);
    if (!s.time_valid) {
      put(message, "Getting the time", Scene::kSize / 2, 250, LV_ALIGN_TOP_MID);
      return;
    }
    const Settings& set = s.settings;
    const int32_t offset = s.forecast ? s.forecast->utc_offset_s : 0;
    const auto current = s.forecast ? forecast_now(*s.forecast, utc) : std::nullopt;

    sky = sky_clock.at(utc, set.lat, set.lon, offset);
    moon = astro::moon_phase(utc);
    southern = set.lat < 0;
    hill = Hill::build(current ? s.forecast : nullptr, utc);
    fade_ms = playing ? kPlayFadeMs : kFadeMs;
    set_weather(current ? current->weather : Weather::Clear, ms);
    on_battery = s.on_battery;
    battery_pct = s.battery_pct;
    if (!playing) shift = text_shift(utc);  // the slow walk would look like shaking
    lv_obj_set_pos(text, int(shift.x), int(shift.y));

    put(temp, current ? format_temp(current->temp_c, set.fahrenheit) : "--", kLeft, kTempLine, LV_ALIGN_TOP_LEFT);
    const int wide = width_of(temp);
    arc_shift = float(std::clamp(wide - kTempRoom, 0, kMaxArcShift));
    // The forecast brings the time zone. No clock is better than a wrong one.
    put(date, s.forecast ? format_date(utc, offset) : "", kRight, kDateLine, LV_ALIGN_TOP_RIGHT);
    put(clock, s.forecast ? format_time(utc, offset, set.clock_24h) : "", kRight, kClockLine, LV_ALIGN_TOP_RIGHT);
    const int beside = width_of(date) + (on_battery ? kBatteryRoom : 0);
    const bool below = kLeft + wide + kGap > kRight - std::max(beside, width_of(clock));
    if (below)
      for (lv_obj_t* label : {date, clock}) lv_obj_set_y(label, lv_obj_get_y_aligned(label) + kBelowTemp - kDateLine);
    battery = {float(kRight - width_of(date) - kBatteryRoom), float((below ? kBelowTemp : kDateLine) - 18)};
    const std::string old = current && !playing ? age_label(s.forecast->fetched_at, utc) : "";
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
      if (const std::tuple want{t, set.lat, set.lon, f->utc_offset_s}; want != l.seen) {  // slow on the board
        l.day = astro::sky_state(t, set.lat, set.lon, f->utc_offset_s).is_day;
        l.moon = astro::moon_phase(t);
        l.seen = want;
      }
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
    if (h.later[0].shown)  // light, because a dark strip cannot be seen at night
      c.band(kStripTop + int(h.shift.y), Scene::kSize, rgb(0xffffff), 50);
    for (const Later& l : h.later)
      if (l.shown) draw_icon(c, l.weather, l.day, l.moon, h.southern, l.x + h.shift.x, l.y - 30 + h.shift.y, 1.2f);
    if (h.on_battery) draw_battery(c, h.battery.x + h.shift.x, h.battery.y + h.shift.y, h.battery_pct);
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

// Reads the finger on the whole screen. The slider and the button pass their touches on to here,
// because every touch keeps the screen awake.
struct Ui::Touch {
  static constexpr uint32_t kHoldMs = 3000, kCloseMs = 30000;
  static constexpr int kTapReach = 20, kSwipeReach = 60;

  const Home& home;
  Screen screen = Screen::Home;
  bool asleep = false;
  DayPlayer player;
  int64_t utc = 0, last_hour = 0;  // from the latest update
  uint32_t anim_ms = 0;
  bool time_valid = false;
  int local_minute = 12 * 60;
  uint32_t last = lv_tick_get(), start = 0;
  bool down = false;  // a finger is on the screen and its gesture has no result yet
  bool on_control = false;
  lv_indev_t* finger = nullptr;
  lv_point_t from{}, to{};

  explicit Touch(const Home& h) : home(h) {
    for (auto code : {LV_EVENT_PRESSED, LV_EVENT_PRESSING, LV_EVENT_RELEASED, LV_EVENT_PRESS_LOST})
      lv_obj_add_event_cb(h.root, on_event, code, this);
  }

  static void on_event(lv_event_t* e) {
    static_cast<Touch*>(lv_event_get_user_data(e))->handle(e);
  }

  void handle(lv_event_t* e) {
    const lv_event_code_t code = lv_event_get_code(e);
    const bool dim = brightness_now(local_minute, idle(), 100) < 100;
    last = lv_tick_get();
    finger = lv_indev_active();
    lv_indev_get_point(finger, &to);
    if (dark_touch(code)) return;
    if (screen == Screen::Setup) return;  // only the program ends the setup
    if (code == LV_EVENT_PRESSED) {
      if (player.playing()) {
        player.stop();
        return finish();
      }
      from = to;
      start = last;
      down = true;
      const lv_obj_t* o = lv_event_get_target_obj(e);
      on_control = screen == Screen::Settings && o != home.root;
      if (dim) finish();
      return;
    }
    if (!down) return;
    const int dx = to.x - from.x, dy = to.y - from.y;
    if (!on_control && std::abs(dy) >= kSwipeReach && std::abs(dy) > std::abs(dx)) {
      if (dy > 0) screen = Screen::Home;
      else if (screen == Screen::Home && time_valid) screen = Screen::Week;
      finish();
    } else if (code == LV_EVENT_RELEASED) {
      down = false;
      // Not a tap if the hold just reached its time, which only update() acts on.
      if (!on_control && !moved() && last - start < kHoldMs) tap();
    } else if (code == LV_EVENT_PRESS_LOST) {
      down = false;
    }
  }

  bool dark_touch(lv_event_code_t code) {
    if (!asleep) return false;
    if (code == LV_EVENT_PRESSED) {
      asleep = false;
      finish();
    }
    return true;
  }

  void tap() {
    if (screen != Screen::Home) screen = Screen::Home;
    else if (time_valid) screen = float(to.y) >= home.hill.y(float(to.x)) ? Screen::Hourly : Screen::SunMoon;
  }

  // Checks the time here and not in an event, because a finger that lies still may send none.
  void update(const AppState& s, int64_t now, uint32_t ms) {
    utc = now;
    anim_ms = ms;
    time_valid = s.time_valid;
    last_hour = time_valid && s.forecast && s.forecast->hour_count ? s.forecast->hours[s.forecast->hour_count - 1u].t : 0;
    if (!last_hour) player.stop();
    const int64_t local = utc + (s.forecast ? s.forecast->utc_offset_s : 0);
    local_minute = s.time_valid && s.forecast ? int((local % 86400 + 86400) % 86400 / 60) : 12 * 60;
    if (down || screen == Screen::Setup) last = lv_tick_get();  // a dark code cannot be scanned
    if (down && !on_control && !moved() && last - start >= kHoldMs) {
      if (screen == Screen::Home) screen = Screen::Settings;
      finish();
    }
    if (idle() >= kCloseMs) screen = Screen::Home;
  }

  bool moved() const { return std::abs(to.x - from.x) > kTapReach || std::abs(to.y - from.y) > kTapReach; }
  uint32_t idle() const { return lv_tick_get() - last; }
  void finish() {  // the rest of this touch means nothing
    down = false;
    if (finger) lv_indev_wait_release(finger);
  }
};

Ui::Ui(lv_obj_t* root, UiActions actions)
    : home_(std::make_unique<Home>(root)),
      details_(std::make_unique<Details>(home_->root, std::move(actions))),
      touch_(std::make_unique<Touch>(*home_)),
      sign_(std::make_unique<SoundSign>(home_->root)) {}
Ui::~Ui() { details_.reset(); }  // its objects lie inside those of the home screen

void Ui::update(const AppState& s, int64_t utc, uint32_t anim_ms) {
  touch_->update(s, utc, anim_ms);
  if (touch_->asleep) return;
  sign_->update();
  details_->update(touch_->screen, s, utc, anim_ms);
  const int64_t shown = touch_->player.shown(utc, anim_ms);
  home_->update(s, shown, anim_ms, touch_->screen == Screen::Home, details_->shade(), playing());
}
void Ui::show(Screen s) {
  touch_->player.stop();
  touch_->asleep = false;
  touch_->screen = s;
  touch_->last = lv_tick_get();
  touch_->down = false;
}
void Ui::play_day() {
  Touch& t = *touch_;
  if (t.screen == Screen::Setup) return;
  const bool stop = t.player.playing();
  show(Screen::Home);
  if (!stop) t.player.start(t.utc, t.last_hour, t.anim_ms);
}
void Ui::set_asleep(bool asleep) {
  if (!asleep) return wake();
  if (touch_->screen != Screen::Setup) show(Screen::Home);
  touch_->asleep = true;
}
bool Ui::asleep() const { return touch_->asleep; }
void Ui::wake() {
  touch_->asleep = false;
  touch_->last = lv_tick_get();
}
void Ui::show_sound(bool on, int volume) { sign_->show(on, volume); }
bool Ui::playing() const { return touch_->player.playing(); }
Screen Ui::screen() const { return touch_->screen; }
uint32_t Ui::ms_since_touch() const { return touch_->idle(); }
