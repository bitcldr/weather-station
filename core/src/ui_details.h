#pragma once
#include <string>
#include <tuple>
#include <vector>

#include "forecast.h"
#include "ui.h"

lv_obj_t* make_label(lv_obj_t* parent, const lv_font_t& font);
// Shows `text` with its baseline at y. x is the left end, the center or the right end.
void put(lv_obj_t* label, const std::string& text, int x, int baseline, lv_align_t align);
// An invisible full-screen object that passes touches on to its parent.
lv_obj_t* make_layer(lv_obj_t* parent);

// The screens over the landscape: sun and moon, hours, week and settings.
class Details {
 public:
  Details(lv_obj_t* root, UiActions actions);
  ~Details();
  void update(Screen screen, const AppState& s, int64_t utc, uint32_t ms);
  float shade() const;  // how dark the landscape is behind the text

 private:
  using Key = std::tuple<Screen, const Forecast*, int64_t, int64_t, bool, bool, bool, bool>;

  static void draw(lv_event_t* e);
  void build(const AppState& s, int64_t utc);
  void build_sun_moon(const AppState& s, int64_t utc);
  void build_hourly(const AppState& s, int64_t utc);
  void build_week(const AppState& s, int64_t utc);
  void build_settings(const AppState& s);
  void build_setup(const SetupNetwork& n);
  void message_no_forecast();
  lv_obj_t* text(const lv_font_t& font, const std::string& t, int x, int baseline, lv_align_t align);

  struct Icon {
    Weather weather;
    bool day;
    double moon;
    float x, y;
  };

  lv_obj_t *root_, *layer_ = nullptr, *scroller_ = nullptr;
  lv_obj_t *percent_ = nullptr, *setup_ = nullptr, *city_ = nullptr, *link_ = nullptr;
  UiActions actions_;
  Key key_{};
  Screen screen_ = Screen::Home;
  std::vector<Icon> icons_;
  double moon_ = 0;
  bool southern_ = false, over_scene_ = false, confirm_ = false;
  uint32_t opened_ = 0, ms_ = 0;
};
