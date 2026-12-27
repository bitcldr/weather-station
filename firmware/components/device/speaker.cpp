#include "speaker.h"

#include <esp_codec_dev.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "bsp/esp-bsp.h"
#include "mixer.h"
#include "sounds.h"

namespace device {
namespace {

constexpr char kTag[] = "speaker";
constexpr int kLoudness = 85;  // percent of the sound chip, the mixer does the rest
constexpr size_t kBlock = 512;
constexpr int kPriority = 12;  // above the drawing helper, because a gap in the sound is worse than a late frame

portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
SoundChoice wanted{Sound::None, 0};
int volume = 3;
TaskHandle_t task;

bool open(esp_codec_dev_handle_t speaker) {
  esp_codec_dev_sample_info_t format = {};
  format.sample_rate = kSampleRate;
  format.channel = 1;
  format.bits_per_sample = 16;
  if (esp_codec_dev_open(speaker, &format) == ESP_CODEC_DEV_OK &&
      esp_codec_dev_set_out_vol(speaker, kLoudness) == ESP_CODEC_DEV_OK)
    return true;
  esp_codec_dev_close(speaker);  // a half open chip would report success on the next try and stay silent
  return false;
}

void run(void*) {
  static Mixer mixer(sound_clip);
  static int16_t block[kBlock];
  const esp_codec_dev_handle_t speaker = bsp_audio_codec_speaker_init();
  if (!speaker) {
    ESP_LOGE(kTag, "the sound chip does not answer");
    vTaskSuspend(nullptr);
  }
  bool playing = false;
  for (;;) {
    taskENTER_CRITICAL(&lock);
    const SoundChoice choice = wanted;
    const int level = volume;
    taskEXIT_CRITICAL(&lock);
    mixer.play(choice);
    mixer.set_volume(level);
    if (mixer.silent()) {
      // A closed chip also switches the amplifier off, which would hiss in a quiet room.
      if (playing) esp_codec_dev_close(speaker);
      playing = false;
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      continue;
    }
    if (!playing && !(playing = open(speaker))) {
      ESP_LOGE(kTag, "the sound chip does not start");
      vTaskDelay(pdMS_TO_TICKS(5000));
      continue;
    }
    mixer.render(block, kBlock);
    if (esp_codec_dev_write(speaker, block, sizeof block) != ESP_CODEC_DEV_OK) vTaskDelay(pdMS_TO_TICKS(100));
  }
}

}  // namespace

void speaker_play(SoundChoice c) {
  taskENTER_CRITICAL(&lock);
  const bool changed = c.sound != wanted.sound || c.level != wanted.level;
  wanted = c;
  taskEXIT_CRITICAL(&lock);
  if (!changed) return;
  if (task) xTaskNotifyGive(task);
  else if (xTaskCreatePinnedToCore(run, "speaker", 5120, nullptr, kPriority, &task, 0) != pdPASS) task = nullptr;
}

void speaker_volume(int level) {
  taskENTER_CRITICAL(&lock);
  volume = level;
  taskEXIT_CRITICAL(&lock);
}

}  // namespace device
