// The weather station in a window on the Mac.
// Left/right: 15 minutes. 1-7: weather. M: next day. P: play a day.
// N: the next 24 hours, like the button on the device. X: mixed weather.
// D: display off or on. S: sound. V: volume.
// F: Fahrenheit and 12-hour time. B: battery. O: no forecast.
// The mouse is the finger: tap, swipe up or down, or hold for 3 seconds.
#include <SDL2/SDL.h>
#include <lvgl.h>

#include <cmath>
#include <ctime>
#include <utility>

#include "astro.h"
#include "forecast.h"
#include "mixer.h"
#include "sounds.h"
#include "ui.h"

namespace {

constexpr double kLat = 51.5, kLon = -0.12;  // a sample place, not the owner's

struct Sim {
  int64_t utc = std::time(nullptr);
  Weather weather = Weather::Clear;
  uint8_t brightness = 80;
  bool show_sound = false, power = false, play_day = false, mixed = false, play = false, quit = false, us = false, battery = false, offline = false;
  SoundSwitch sound{{}};
} sim;

Mixer mixer(sound_clip);  // the sound thread uses it as well, under SDL's lock

SDL_AudioDeviceID open_speaker() {
  SDL_AudioSpec want{};
  want.freq = kSampleRate;
  want.format = AUDIO_S16SYS;
  want.channels = 1;
  want.samples = 512;
  want.callback = [](void*, Uint8* out, int bytes) { mixer.render(reinterpret_cast<int16_t*>(out), size_t(bytes) / 2); };
  const SDL_AudioDeviceID id = SDL_OpenAudioDevice(nullptr, 0, &want, nullptr, 0);
  if (id) SDL_PauseAudioDevice(id, 0);
  else SDL_Log("No sound: %s", SDL_GetError());
  return id;
}

Forecast sample_forecast(int64_t now) {
  Forecast f{};
  f.fetched_at = now;
  const int64_t first = now / 3600 * 3600 - 3 * 3600;
  f.hour_count = 168;
  f.current = {now, 0, 12, 20, sim.weather};
  for (int i = 0; i < 168; ++i) {
    const int64_t t = first + i * 3600LL;
    const float temp = 18 + 5 * std::cos(float((t % 86400) / 3600.0 - 15) * 0.2618f);
    const Weather w = sim.mixed ? Weather(size_t(t / 14400) % kWeatherCount) : sim.weather;
    f.hours[size_t(i)] = {t, temp, 12, 20, w};
  }
  f.day_count = 7;
  for (int i = 0; i < 7; ++i)
    f.days[size_t(i)] = {now / 86400 * 86400 + i * 86400LL, float(21 + i % 4), float(11 + i % 3), 20,
                         Weather((int(sim.weather) + i) % kWeatherCount)};
  f.current.temp_c = forecast_at(f, now)->temp_c;
  return f;
}

int on_event(void*, SDL_Event* e) {
  if (e->type == SDL_QUIT) sim.quit = true;
  if (e->type != SDL_KEYDOWN) return 0;
  const auto key = e->key.keysym.sym;
  if (key == SDLK_LEFT) sim.utc -= 900;
  if (key == SDLK_RIGHT) sim.utc += 900;
  if (key == SDLK_m) sim.utc += 86400;
  if (key == SDLK_p) sim.play = !sim.play;
  if (key == SDLK_n) sim.play_day = true;
  if (key == SDLK_d) sim.power = true;
  if (key == SDLK_s) sim.sound.toggle(SDL_GetTicks(), false);
  if (key == SDLK_v) sim.sound.next_volume();
  if (key == SDLK_s || key == SDLK_v) sim.show_sound = true;
  if (key == SDLK_x) sim.mixed = !sim.mixed;
  if (key == SDLK_f) sim.us = !sim.us;
  if (key == SDLK_b) sim.battery = !sim.battery;
  if (key == SDLK_o) sim.offline = !sim.offline;
  if (key >= SDLK_1 && key <= SDLK_7) sim.weather = Weather(key - SDLK_1);
  return 0;
}

}  // namespace

int main() {
  lv_init();
  lv_tick_set_cb(SDL_GetTicks);
  lv_display_t* display = lv_sdl_window_create(480, 480);
  lv_sdl_window_set_zoom(display, 2);
  lv_sdl_window_set_title(display, "Weather station");
  lv_sdl_mouse_create();
  SDL_AddEventWatch(on_event, nullptr);

  Ui ui(lv_screen_active(), {[](uint8_t v) { sim.brightness = v; }, [] { SDL_Log("Setup starts"); }});
  SDL_InitSubSystem(SDL_INIT_AUDIO);
  const SDL_AudioDeviceID speaker = open_speaker();
  uint32_t last = SDL_GetTicks();
  while (!sim.quit) {
    const uint32_t now = SDL_GetTicks();
    if (sim.play) sim.utc += int64_t(now - last) * 86400 / 30000;  // one day in 30 seconds
    last = now;
    const Forecast forecast = sample_forecast(sim.utc);
    AppState state{};
    state.settings = {"London", kLat, kLon, sim.us, !sim.us, sim.brightness};
    state.forecast = sim.offline ? nullptr : &forecast;
    state.time_valid = true;
    state.link = sim.offline ? Link::Offline : Link::Online;
    state.on_battery = sim.battery;
    state.battery_pct = 70;
    state.version = "simulator";
    if (std::exchange(sim.play_day, false)) ui.play_day();
    if (std::exchange(sim.power, false)) ui.set_asleep(!ui.asleep());
    lv_obj_set_style_bg_color(lv_layer_top(), lv_color_black(), 0);
    lv_obj_set_style_bg_opa(lv_layer_top(), ui.asleep() ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    const bool day = astro::sky_state(sim.utc, kLat, kLon, 0).is_day;
    if (speaker) SDL_LockAudioDevice(speaker);
    mixer.play(sim.sound.playing(now, false) ? sound_for(sim.weather, day) : SoundChoice{Sound::None, 0});
    mixer.set_volume(sim.sound.settings().volume);
    if (speaker) SDL_UnlockAudioDevice(speaker);
    if (std::exchange(sim.show_sound, false)) ui.show_sound(sim.sound.playing(now, false), sim.sound.settings().volume);
    ui.update(state, sim.utc, now);
    lv_timer_handler();
    SDL_Delay(8);
  }
  return 0;
}
