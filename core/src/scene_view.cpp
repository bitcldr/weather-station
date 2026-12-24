#include "scene_view.h"

namespace {

void on_event(lv_event_t* e) {
  if (lv_event_get_code(e) == LV_EVENT_COVER_CHECK) {
    lv_event_set_cover_res(e, LV_COVER_RES_COVER);  // nothing below needs drawing
    return;
  }
  const auto* scene = static_cast<const Scene*>(lv_event_get_user_data(e));
  const lv_layer_t* layer = lv_event_get_layer(e);
  const lv_area_t& strip = layer->buf_area;
  scene->draw(reinterpret_cast<uint16_t*>(layer->draw_buf->data), strip.y1, lv_area_get_height(&strip));
}

// The scene fills complete rows, so LVGL must never ask for a narrower area.
void widen(lv_event_t* e) {
  auto* area = static_cast<lv_area_t*>(lv_event_get_param(e));
  if (!area) return;
  area->x1 = 0;
  area->x2 = Scene::kSize - 1;
}

}  // namespace

lv_obj_t* scene_view_create(lv_obj_t* parent, const Scene* scene) {
  lv_obj_t* view = lv_obj_create(parent);
  lv_obj_remove_style_all(view);
  lv_obj_set_size(view, Scene::kSize, Scene::kSize);
  lv_obj_set_scrollable(view, false);
  void* user = const_cast<Scene*>(scene);
  lv_obj_add_event_cb(view, on_event, LV_EVENT_COVER_CHECK, user);
  lv_obj_add_event_cb(view, on_event, LV_EVENT_DRAW_MAIN, user);
  lv_display_add_event_cb(lv_obj_get_display(parent), widen, LV_EVENT_INVALIDATE_AREA, nullptr);
  return view;
}
