#pragma once
#include <lvgl.h>

#include <functional>
#include <memory>

#include "app_state.h"

class Details;
class SoundSign;

enum class Screen : uint8_t { Home, SunMoon, Hourly, Week, Settings, Setup };

struct UiActions {
  std::function<void(uint8_t)> set_brightness;  // percent, often called while the slider moves
  std::function<void()> start_setup;
};

// All screens of the weather station.
class Ui {
 public:
  Ui(lv_obj_t* root, UiActions actions);
  ~Ui();
  void update(const AppState& s, int64_t utc, uint32_t anim_ms);  // once per frame
  void show(Screen s);
  Screen screen() const;
  void play_day();  // plays the next 24 hours, or stops if they play already
  bool playing() const;
  // While asleep, nothing is drawn. A touch or show() ends it, and that touch does nothing else.
  void set_asleep(bool asleep);
  bool asleep() const;
  void wake();  // ends the sleep and counts as a touch
  void show_sound(bool on, int volume);  // for two seconds, volume 1 to 5
  uint32_t ms_since_touch() const;

 private:
  struct Home;
  struct Touch;
  std::unique_ptr<Home> home_;
  std::unique_ptr<Details> details_;
  std::unique_ptr<Touch> touch_;
  std::unique_ptr<SoundSign> sign_;
};
