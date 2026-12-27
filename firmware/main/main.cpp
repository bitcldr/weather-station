// Connects the parts. The LVGL task draws on core 1, the network runs on core 0, and app_main()
// passes changes between them. Everything in `state` belongs to the LVGL lock.
#include <esp_app_desc.h>
#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_system.h>
#include <esp_task_wdt.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <sys/time.h>

#include <atomic>
#include <ctime>

#include "astro.h"
#include "clock_chip.h"
#include "display.h"
#include "fetch.h"
#include "forecast.h"
#include "keys.h"
#include "motion.h"
#include "policy.h"
#include "portal.h"
#include "power.h"
#include "speaker.h"
#include "storage.h"
#include "timesync.h"
#include "turn.h"
#include "ui.h"
#include "wifi.h"

namespace {

constexpr int kFirstBrightness = 80;
constexpr int64_t kSecond = 1000000;                // esp_timer counts microseconds
constexpr int64_t kSetupWait = 5 * 60 * kSecond;    // for a phone, if the device was set up before
constexpr uint32_t kDarkInterval = 50;               // ms, while the display is off
constexpr int64_t kReportEvery = 10 * 60 * kSecond;

Forecast forecast;
AppState state{};
Ui* ui;
std::atomic<bool> setup_wanted{false};
std::atomic<int64_t> internet_time{0};
// Only app_main() uses these two.
SoundSwitch sound{{}};
int64_t next_sound_check = 0;

void read_power(int64_t t) {
  static int64_t next = 0;
  if (t < next) return;
  next = t + 2 * kSecond;
  const device::Power p = device::power_read();
  if (p.on_battery != state.on_battery) ESP_LOGI("power", "on battery %d, %d percent", p.on_battery, p.pct);
  state.on_battery = p.on_battery;
  state.battery_pct = p.pct;
}

// Returns the new direction if the picture must turn now, or -1.
int read_turn(int64_t t) {
  static Turn turn;
  static int turned = 0;
  static int64_t next = 0;
  if (t < next) return -1;
  next = t + kSecond / 10;
  const auto g = device::gravity_read();
  if (!g) return -1;
  const int quarters = turn.update(g->x, g->y, g->z, uint32_t(t / 1000));
  // A finger on the screen would jump to another place, so the turn waits for it.
  if (quarters == turned || ui->ms_since_touch() <= 300) return -1;
  return turned = quarters;
}

bool night_now() {  // needs the LVGL lock
  if (!state.time_valid || !state.forecast) return false;
  return is_night(int((time(nullptr) + forecast.utc_offset_s) % 86400 / 60));
}

// Fits the sound to the weather, the time and the owner's wish.
void update_sound(int64_t t) {
  if (t < next_sound_check) return;
  next_sound_check = t + kSecond;
  static astro::SkyClock sky;
  SoundChoice c{Sound::None, 0};
  {
    device::DisplayLock lock;
    const int64_t utc = time(nullptr);
    const auto now = state.time_valid && state.forecast ? forecast_now(forecast, utc) : std::nullopt;
    if (now && sound.playing(t / 1000, night_now()))
      c = sound_for(now->weather, sky.at(utc, state.settings.lat, state.settings.lon, forecast.utc_offset_s).is_day);
  }
  device::speaker_volume(sound.settings().volume);
  device::speaker_play(c);
}

// Waits until the owner is done, because flash memory wears out.
void save_sound_settings(int64_t t) {
  static SoundSettings saved = sound.settings(), seen = saved;
  static int64_t since = 0;
  const auto same = [](SoundSettings a, SoundSettings b) { return a.on == b.on && a.volume == b.volume; };
  const SoundSettings now = sound.settings();
  if (!same(now, seen)) {
    seen = now;
    since = t;
  }
  if (!same(now, saved) && t - since >= 3 * kSecond && device::save_sound(now)) saved = now;
}

void handle_keys() {
  while (const auto k = device::keys_next()) {
    device::DisplayLock lock;
    const bool was_dark = ui->asleep();
    if (k->key == device::Key::Power) {
      ui->set_asleep(!was_dark);
    } else if (k->key == device::Key::Boot && k->press == Press::Short && ui->screen() != Screen::Setup) {
      ui->wake();
      if (!was_dark) ui->play_day();
    } else if (k->key == device::Key::Custom && ui->screen() != Screen::Setup) {
      const int64_t t = esp_timer_get_time();
      if (k->press == Press::Short) sound.toggle(t / 1000, night_now());
      else sound.next_volume();
      next_sound_check = 0;
      if (was_dark) continue;  // the display stays off
      ui->wake();
      ui->show_sound(sound.playing(t / 1000, night_now()), sound.settings().volume);
    }
  }
}

void draw(lv_timer_t* timer) {
  static const bool watched = esp_task_wdt_add(nullptr) == ESP_OK;
  if (watched) esp_task_wdt_reset();
  const int64_t t = esp_timer_get_time(), utc = time(nullptr);
  read_power(t);
  state.time_valid = net::time_valid();
  state.link = net::link();
  if (state.link == Link::Online && net::fetch_failing()) state.link = Link::Offline;  // Wi-Fi without internet
  lv_timer_set_period(timer, ui->asleep() ? kDarkInterval : uint32_t(frame_interval_ms(state.on_battery)));
  ui->update(state, utc, uint32_t(t / 1000));

  // The screen stays dark for the one frame in which half of the picture is still turned the old way.
  const int quarters = read_turn(t);
  int brightness = 0;
  if (quarters < 0 && !ui->asleep()) {
    brightness = state.settings.brightness;
    if (state.time_valid && state.forecast) {
      const int minute = int((utc + forecast.utc_offset_s) % 86400 / 60);
      brightness = brightness_now(minute, ui->ms_since_touch(), brightness);
    }
  }
  static int shown = -1;
  if (brightness != shown) device::display_brightness(shown = brightness);
  if (quarters >= 0) device::display_turn(quarters);
  device::frame_rendered(float(esp_timer_get_time() - t) / 1000);
}

void on_forecast(const Forecast& f) {
  {
    device::DisplayLock lock;
    forecast = f;
    state.forecast = &forecast;
  }
  device::save_forecast(f, f.fetched_at);
}

// Saves a new brightness after the slider rests, because flash memory wears out.
void save_brightness(uint8_t now, int64_t t) {
  static int saved = -1, seen = -1;
  static int64_t since = 0;
  if (saved < 0) saved = now;
  if (now != seen) {
    seen = now;
    since = t;
  }
  if (now == saved || t - since < 3 * kSecond) return;
  Settings s;
  if (!device::load_settings(s)) return;  // before the first setup
  s.brightness = now;
  if (device::save_settings(s)) saved = now;
}

void report(int64_t t) {
  static int64_t next = 60 * kSecond;
  if (t < next) return;
  next = t + kReportEvery;
  const device::FrameStats s = device::frame_stats();
  ESP_LOGI("health", "%d min, %.1f fps, free psram %u, free ram %u, largest block %u", int(t / kSecond / 60), s.fps,
           unsigned(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)), unsigned(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
           unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)));
}

// Opens the setup, waits for the phone, and applies the result.
void run_setup(bool was_ready) {
  device::speaker_play({Sound::None, 0});  // the main loop, which knows the night, starts it again
  net::fetch_pause();
  const net::SetupInfo network = net::portal_start();
  {
    device::DisplayLock lock;
    state.setup = {network.ssid.c_str(), network.password.c_str(), false};
    ui->show(Screen::Setup);
  }
  Settings changed;
  {
    device::DisplayLock lock;
    changed = state.settings;
  }
  int64_t last_phone = esp_timer_get_time();
  while (!net::portal_finished(changed)) {
    vTaskDelay(pdMS_TO_TICKS(100));
    handle_keys();
    const bool phone = net::wifi_phone_connected();
    if (phone) last_phone = esp_timer_get_time();
    // Somebody opened the setup but does not want it. A restart returns to the stored settings.
    if (was_ready && esp_timer_get_time() - last_phone > kSetupWait) esp_restart();
    device::DisplayLock lock;
    state.setup.phone_connected = phone;
  }
  device::save_settings(changed);
  {
    device::DisplayLock lock;
    if (changed.lat != state.settings.lat || changed.lon != state.settings.lon) state.forecast = nullptr;
    state.settings = changed;
    state.setup = {};
    ui->show(Screen::Home);
  }
  net::fetch_start(changed, on_forecast);
}

}  // namespace

extern "C" void app_main() {
  device::storage_start();
  bool ready = device::load_settings(state.settings);
  if (!ready) state.settings.brightness = kFirstBrightness;
  if (SoundSettings s; device::load_sound(s)) sound = SoundSwitch(s);
  state.version = esp_app_get_description()->version;
  if (ready && device::load_forecast(forecast)) state.forecast = &forecast;
  device::display_start();
  if (const auto utc = device::rtc_read()) {
    const timeval now = {time_t(*utc), 0};
    settimeofday(&now, nullptr);
  }
  {
    device::DisplayLock lock;
    ui = new Ui(lv_screen_active(), {[](uint8_t v) { state.settings.brightness = v; }, [] { setup_wanted = true; }});
    lv_timer_create(draw, uint32_t(frame_interval_ms(false)), nullptr);
  }
  save_sound_settings(0);  // remembers the stored settings before the first press can change them
  device::keys_start();
  ready = ready && net::wifi_start();
  net::time_start([](int64_t utc) { internet_time = utc; });
  if (ready) net::fetch_start(state.settings, on_forecast);
  setup_wanted = !ready;

  for (;;) {
    handle_keys();
    if (setup_wanted.exchange(false)) {
      run_setup(ready);
      ready = true;
      setup_wanted = false;  // from taps while the setup opened
    }
    if (const int64_t utc = internet_time.exchange(0)) device::rtc_write(utc);
    const int64_t t = esp_timer_get_time();
    uint8_t brightness;
    {
      device::DisplayLock lock;
      brightness = state.settings.brightness;
    }
    save_brightness(brightness, t);
    update_sound(t);
    save_sound_settings(t);
    report(t);
    vTaskDelay(pdMS_TO_TICKS(20));  // short, because a button must act at once
  }
}
