// The weather station in a window on the Mac.
// Left/right: 15 minutes. 1-6: weather. M: next day. P: play a day. S: save frame.ppm.
#include <SDL2/SDL.h>
#include <lvgl.h>

#include <cmath>
#include <ctime>
#include <fstream>
#include <vector>

#include "astro.h"
#include "scene_view.h"

namespace {

constexpr double kLat = 51.5, kLon = -0.12;  // a sample place, not the owner's

struct Sim {
  int64_t utc = std::time(nullptr);
  Weather weather = Weather::Clear, previous = Weather::Clear;
  uint32_t fade_start = 0;
  bool play = false, quit = false, save = false;
} sim;

Forecast sample_forecast(int64_t now) {
  Forecast f{};
  f.fetched_at = now;
  const int64_t first = now / 3600 * 3600 - 3 * 3600;
  f.hour_count = 168;
  for (int i = 0; i < 168; ++i) {
    const int64_t t = first + i * 3600LL;
    const float temp = 18 + 5 * std::cos(float((t % 86400) / 3600.0 - 15) * 0.2618f);
    f.hours[size_t(i)] = {t, temp, 12, 20, sim.weather};
  }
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
  if (key == SDLK_s) sim.save = true;
  if (key >= SDLK_1 && key <= SDLK_6) {
    sim.previous = sim.weather;
    sim.weather = Weather(key - SDLK_1);
    sim.fade_start = SDL_GetTicks();
  }
  return 0;
}

void save_frame(const Scene& scene) {
  std::vector<uint16_t> px(480 * 480);
  scene.draw(px.data(), 0, 480);
  std::ofstream out("frame.ppm", std::ios::binary);
  out << "P6\n480 480\n255\n";
  for (uint16_t v : px) {
    const Rgb c = from_565(v);
    out.put(char(c.r)).put(char(c.g)).put(char(c.b));
  }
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

  Scene scene;
  lv_obj_t* view = scene_view_create(lv_screen_active(), &scene);
  uint32_t last = SDL_GetTicks();
  while (!sim.quit) {
    const uint32_t now = SDL_GetTicks();
    if (sim.play) sim.utc += int64_t(now - last) * 86400 / 30000;  // one day in 30 seconds
    last = now;
    const Forecast forecast = sample_forecast(sim.utc);
    const Hill hill = Hill::build(&forecast, sim.utc);
    const float fade = std::min(float(now - sim.fade_start) / 2000, 1.f);
    scene.prepare({astro::sky_state(sim.utc, kLat, kLon, 0), astro::moon_phase(sim.utc), false,
                  sim.weather, sim.previous, fade, now, &hill});
    if (sim.save) save_frame(scene);
    sim.save = false;
    lv_obj_invalidate(view);
    lv_timer_handler();
    SDL_Delay(8);
  }
  return 0;
}
