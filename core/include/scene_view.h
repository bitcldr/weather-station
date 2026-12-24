#pragma once
#include <lvgl.h>

#include "scene.h"

// A full-screen LVGL object that shows the scene. The scene draws straight into LVGL's strip
// buffer, because a full-size copy in external memory halves the frame rate on the board.
lv_obj_t* scene_view_create(lv_obj_t* parent, const Scene* scene);
