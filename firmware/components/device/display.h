#pragma once
#include <lvgl.h>

namespace device {

// Starts the panel, touch and LVGL. LVGL runs on core 1. Core 0 stays free for the network.
lv_display_t* display_start();
void display_brightness(int percent);

// LVGL is not thread safe. Hold this lock for every LVGL call outside an LVGL callback.
struct DisplayLock {
  DisplayLock();
  ~DisplayLock();
};

struct FrameStats {
  float fps, render_ms, flush_ms;
};
void frame_rendered(float ms);  // call once per frame with the time the scene took
FrameStats frame_stats();       // average since the last call

}  // namespace device
