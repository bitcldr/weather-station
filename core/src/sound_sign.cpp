#include "sound_sign.h"

#include "gfx.h"

namespace {

constexpr uint32_t kShowMs = 2000;
constexpr int kPlateW = 208, kPlateH = 104, kIcon = 60, kBarW = 10, kBarGap = 8;
constexpr Rgb kWhite = rgb(0xffffff);

std::vector<uint8_t> speaker(bool on) {
  std::vector<uint16_t> px(kIcon * kIcon, 0);
  Canvas c(px.data(), kIcon, kIcon);
  const Point body[] = {{4, 21}, {16, 21}, {32, 7}, {32, 53}, {16, 39}, {4, 39}};
  c.polygon(body, 6, kWhite);
  if (on) {
    const Point wave[] = {{41, 20}, {45, 25}, {46, 30}, {45, 35}, {41, 40}};
    for (int i = 0; i < 4; ++i) c.line(wave[i], wave[i + 1], 4, kWhite);
  } else {
    c.line({41, 22}, {56, 38}, 4, kWhite);
    c.line({56, 22}, {41, 38}, 4, kWhite);
  }
  std::vector<uint8_t> alpha(px.size());
  for (size_t i = 0; i < px.size(); ++i) alpha[i] = from_565(px[i]).g;
  return alpha;
}

lv_image_dsc_t image_of(const std::vector<uint8_t>& alpha) {
  lv_image_dsc_t d{};
  d.header.magic = LV_IMAGE_HEADER_MAGIC;
  d.header.cf = LV_COLOR_FORMAT_A8;
  d.header.w = d.header.h = d.header.stride = kIcon;
  d.data_size = uint32_t(alpha.size());
  d.data = alpha.data();
  return d;
}

lv_obj_t* box(lv_obj_t* parent, int w, int h, lv_color_t color) {
  lv_obj_t* o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  lv_obj_set_size(o, w, h);
  lv_obj_set_clickable(o, false);
  lv_obj_set_style_bg_color(o, color, 0);
  return o;
}

}  // namespace

SoundSign::SoundSign(lv_obj_t* parent)
    : on_(speaker(true)), off_(speaker(false)), on_image_(image_of(on_)), off_image_(image_of(off_)) {
  plate_ = box(parent, kPlateW, kPlateH, lv_color_hex(0x0c183a));
  lv_obj_center(plate_);
  lv_obj_set_style_radius(plate_, 28, 0);
  lv_obj_set_style_bg_opa(plate_, LV_OPA_70, 0);
  icon_ = lv_image_create(plate_);
  lv_obj_set_clickable(icon_, false);
  lv_obj_set_style_image_recolor(icon_, lv_color_white(), 0);
  lv_obj_set_style_image_recolor_opa(icon_, LV_OPA_COVER, 0);
  for (int i = 0; i < kLevels; ++i) {
    bars_[i] = box(plate_, kBarW, 18 + i * 9, lv_color_white());
    lv_obj_set_style_radius(bars_[i], 4, 0);
    lv_obj_align(bars_[i], LV_ALIGN_BOTTOM_LEFT, 96 + i * (kBarW + kBarGap), -(kPlateH - 54) / 2);
  }
  lv_obj_set_hidden(plate_, true);
}

void SoundSign::show(bool on, int volume) {
  lv_image_set_src(icon_, on ? &on_image_ : &off_image_);
  lv_obj_align(icon_, on ? LV_ALIGN_LEFT_MID : LV_ALIGN_CENTER, on ? 22 : 0, 0);
  for (int i = 0; i < kLevels; ++i) {
    lv_obj_set_hidden(bars_[i], !on);
    lv_obj_set_style_bg_opa(bars_[i], i < volume ? LV_OPA_COVER : LV_OPA_30, 0);
  }
  lv_obj_move_foreground(plate_);
  lv_obj_set_hidden(plate_, false);
  since_ = lv_tick_get();
}

void SoundSign::update() {
  if (!lv_obj_is_hidden(plate_) && lv_tick_elaps(since_) >= kShowMs) lv_obj_set_hidden(plate_, true);
}
