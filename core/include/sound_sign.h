#pragma once
#include <lvgl.h>

#include <vector>

// A sign in the center that shows the sound state for two seconds. It consists of LVGL objects
// only: what a Canvas draws would end up below the labels of the screen.
class SoundSign {
 public:
  explicit SoundSign(lv_obj_t* parent);
  void show(bool on, int volume);
  void update();  // hides the sign when its time is over

 private:
  static constexpr int kLevels = 5;
  lv_obj_t *plate_, *icon_, *bars_[kLevels];
  std::vector<uint8_t> on_, off_;  // the pictures of the speaker
  lv_image_dsc_t on_image_{}, off_image_{};
  uint32_t since_ = 0;
};
