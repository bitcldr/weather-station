#include "scene_view.h"

namespace {

ShareWork share_work = nullptr;

struct Part {
  const Scene* scene;
  uint16_t* rows;
  int y0, count;
};
void draw_part(void* p) {
  const Part& part = *static_cast<const Part*>(p);
  part.scene->draw(part.rows, part.y0, part.count);
}

void draw(lv_event_t* e) {
  const auto* scene = static_cast<const Scene*>(lv_event_get_user_data(e));
  const lv_layer_t* layer = lv_event_get_layer(e);
  const lv_area_t& strip = layer->buf_area;
  const int rows = lv_area_get_height(&strip), half = share_work ? rows / 2 : 0;
  Part a{scene, reinterpret_cast<uint16_t*>(layer->draw_buf->data), strip.y1, half};
  Part b{scene, a.rows + half * Scene::kSize, strip.y1 + half, rows - half};
  if (half) share_work(draw_part, &a, &b);
  else draw_part(&b);
}

// Tells LVGL that nothing below the scene needs drawing. LVGL starts with this answer, but the
// object has no background of its own, so LVGL's default handler would change it. A background
// below must never be queued: on the board a second thread fills it, at times after the scene is
// already in the strip.
void cover(lv_event_t* e) { lv_event_stop_processing(e); }

// The scene fills complete rows, so LVGL must never ask for a narrower area.
void widen(lv_event_t* e) {
  auto* area = static_cast<lv_area_t*>(lv_event_get_param(e));
  if (!area) return;
  area->x1 = 0;
  area->x2 = Scene::kSize - 1;
}

}  // namespace

void scene_view_share(ShareWork share) { share_work = share; }

lv_obj_t* scene_view_create(lv_obj_t* parent, const Scene* scene) {
  lv_obj_t* view = lv_obj_create(parent);
  lv_obj_remove_style_all(view);
  lv_obj_set_size(view, Scene::kSize, Scene::kSize);
  lv_obj_set_scrollable(view, false);
  lv_obj_set_clickable(view, false);
  void* user = const_cast<Scene*>(scene);
  lv_obj_add_event_cb(view, cover, lv_event_code_t(LV_EVENT_COVER_CHECK | LV_EVENT_PREPROCESS), nullptr);
  lv_obj_add_event_cb(view, draw, LV_EVENT_DRAW_MAIN, user);
  lv_display_add_event_cb(lv_obj_get_display(parent), widen, LV_EVENT_INVALIDATE_AREA, nullptr);
  return view;
}
