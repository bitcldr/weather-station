#pragma once
#include <lvgl.h>

#include <memory>

#include "app_state.h"

// All screens of the weather station.
class Ui {
 public:
  explicit Ui(lv_obj_t* root);
  ~Ui();
  void update(const AppState& s, int64_t utc, uint32_t anim_ms);  // once per frame

 private:
  struct Home;
  std::unique_ptr<Home> home_;
};
