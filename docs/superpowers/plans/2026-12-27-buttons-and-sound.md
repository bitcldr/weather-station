# Buttons and Nature Sounds Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Give the three buttons of the weather station a purpose: display off, nature sounds, and a 15 second playback of the next 24 hours.

**Architecture:** All decisions (button timing, sound choice, mixing, playback time) are portable C++ in `core/`, tested on the Mac. `firmware/components/device` reads the keys and feeds the sound chip. `Ui` owns the playback and the sleeping state, because both change what a touch means.

**Tech Stack:** C++17, LVGL 9.6.1, ESP-IDF v5.5.7, board package `waveshare/esp32_s3_touch_amoled_2_16` 2.0.2 (includes `esp_codec_dev` for the ES8311), SDL2, doctest, Python 3 with ffmpeg for the sound tool.

**Spec:** `docs/superpowers/specs/2026-12-27-buttons-and-sound-design.md`

## Global Constraints

- `core/` includes no ESP-IDF header and never reads a clock. Time arrives as a parameter.
- At least 20 frames per second in the storm scene with sound on, and during playback.
- Recordings are CC0 only. The repository lists the source page of each one.
- Samples: 22,050 per second, mono, IMA ADPCM with 4 bits per sample. All five loops together: 1.3 MB at most.
- At first, sound is off, and only the owner turns it on. Night is 22:00 to 07:00 local time.
- `Settings` and its stored version do not change, so an update needs no new setup.
- Do not run `tools/test_board.sh` in this plan, because it removes the owner's settings.
- The source code and the logs contain no password, network name, or location.
- Comments explain a reason, not an action. Commit messages have no co-author line.

## Review Focus

1. The night limit passes while sound plays, or a 30 minute night sound runs past 07:00. The sound follows the last wish of the owner and never starts alone at night. (Task 4)
2. The weather changes twice within one fade, or the owner presses the sound button quickly many times. There is no click and no stuck sound. (Task 4)
3. The internet time or a new forecast arrives during playback. Playback ends normally and does not read old data. (Task 2)
4. The first touch on a dark screen, also in the middle of a swipe or a 3 second hold. It only wakes the screen. (Task 3)
5. Boot is held while the station starts, or a button is stuck down. The station still works. Only the volume steps can repeat without end. (Task 3)

## File Structure

```text
core/include/day_player.h   seconds since the press -> time to show
core/include/buttons.h      raw key state -> short press or hold steps
core/include/soundscape.h   which sound, how loud, on or off
core/include/mixer.h        ADPCM decoder, loops, fades, volume
core/assets/sounds/         five .adpcm files and SOURCES.md
tools/make_sounds.py        recording -> ADPCM loop without a gap
firmware/components/device/keys.{h,cpp}      GPIO18, GPIO0, power chip key
firmware/components/device/speaker.{h,cpp}   task that feeds the ES8311
```

---

### Task 1: Measure the two risks (throwaway code, no commit)

**Files:** temporary changes in `firmware/main/main.cpp` only.

- [ ] **Step 1:** Read the AXP2101 data sheet. Find the key event status bits, their enable bits, the press time for power-off, and its enable bit. Write the addresses and page numbers into the ledger.
- [ ] **Step 2:** Pass `utc + (t / 1000 % 15000) * 86400 / 15000` to `ui->update` and log `frame_stats()` every 5 seconds. Flash with `tools/flash.sh`.
  Expected: a frame rate in the log. If it is 20 or more, Task 2 needs no change to `Scene`. If it is less, do Step 5 of Task 2.
- [ ] **Step 3:** Read GPIO18, GPIO0, and the key status of the AXP2101 every 50 ms. Log each change. Ask the owner to press each button, then hold Power for 10 seconds.
  Expected: one event per press for each button, and a known result of the long hold.
- [ ] **Step 4:** Restore the file: `git restore firmware/main/main.cpp`. Record the results in the ledger.

### Task 2: Show me the day

**Files:**
- Create: `core/include/day_player.h`, `core/src/day_player.cpp`, `tests/test_day_player.cpp`
- Modify: `core/include/ui.h`, `core/src/ui.cpp`, `sim/main.cpp` (key N), `tests/test_ui.cpp`
- Modify only if Task 1 measured less than 20 fps: `core/include/scene.h`, `core/src/scene.cpp`, `tests/test_scene.cpp`

**Interfaces:**
- Produces:
  ```cpp
  constexpr uint32_t kPlayMs = 15000;
  class DayPlayer {
   public:
    void start(int64_t utc, int64_t last_hour, uint32_t ms);  // nothing if last_hour <= utc
    void stop();
    bool playing() const;
    int64_t shown(int64_t utc, uint32_t ms);  // returns utc when not playing, and ends itself
  };
  void Ui::play_day();        // starts, or stops if it plays. Nothing without time, forecast, or in the setup
  bool Ui::playing() const;
  ```

- [ ] **Step 1: Write the failing tests for `DayPlayer`**

```cpp
TEST_CASE("playback runs through 24 hours in 15 seconds and ends") {
  DayPlayer p;
  p.start(1000000, 1000000 + 7 * 86400, 500);
  CHECK(p.shown(1000000, 500) == 1000000);
  CHECK(p.shown(1000007, 500 + 7500) == 1000000 + 43200);
  CHECK(p.shown(1000015, 500 + 15000) == 1000015);
  CHECK_FALSE(p.playing());
}
TEST_CASE("playback keeps its speed and stops at the last hour") {
  DayPlayer p;
  p.start(1000000, 1000000 + 43200, 0);
  CHECK(p.shown(1000003, 3750) == 1000000 + 21600);
  CHECK(p.shown(1000008, 7500) == 1000008);
  CHECK_FALSE(p.playing());
}
TEST_CASE("playback without hours ahead does not start") {
  DayPlayer p;
  p.start(1000000, 1000000, 0);
  CHECK_FALSE(p.playing());
}
TEST_CASE("playback survives the wrap of the millisecond counter") {
  DayPlayer p;
  p.start(1000000, 1000000 + 86400, 0xffffff00u);
  CHECK(p.shown(1000007, 0xffffff00u + 7500u) == 1000000 + 43200);
}
```

- [ ] **Step 2:** Run `tools/test.sh`. Expected: the build fails because `day_player.h` is missing. Implement `DayPlayer`, run again, expected: pass.

- [ ] **Step 3: Write the failing UI tests** in `tests/test_ui.cpp`, with the existing fixture:
  - `"play: the clock and temperature follow the played time"`: 7.5 seconds after `play_day()`, the clock label shows the time 12 hours ahead and the temperature label shows `forecast_at` for that time.
  - `"play: the text stands still and shows no age"`: during playback the text layer keeps the position it had at the start, and the age label is empty although the played time is more than 2 hours after `fetched_at`.
  - `"play: starts on the home screen"`: from Hourly, `play_day()` gives `screen() == Screen::Home`.
  - `"play: a touch or a second press stops it and does nothing else"`: after a tap on the sky, `playing()` is false and `screen()` is Home.
  - `"play: nothing without a forecast, without the time, or in the setup"`: `playing()` stays false, and the setup screen stays open.
  - `"play: a forecast that arrives or disappears during playback is safe"`: replace `state.forecast`, then set it to null. Labels show the new values, then `"--"`, and playback ends.

- [ ] **Step 4:** Implement. `Ui::update` asks the player for the time to show. It passes this time and a `playing` flag to `Home::update`. The flag freezes `text_shift` and hides the age. It also shortens the weather fade from 2000 to 400 ms, because one played hour takes 625 ms. `Touch` keeps the real time. Run `tools/test.sh`, expected: pass, golden pictures unchanged.

- [ ] **Step 5 (only if needed):** Add `bool hurried` to `SceneInput`. While it is true, `backdrop_is_old` accepts the old backdrop for up to 100 ms. Test: two `prepare` calls 50 ms apart with a moved sun give the same sky pixels, and a call 100 ms after the last redraw gives new ones. The sun and moon themselves move in every frame.

- [ ] **Step 6:** Start the simulator, press N, and look at a mixed forecast. Commit: `Play the next 24 hours in 15 seconds`.

### Task 3: Buttons and display off

**Files:**
- Create: `core/include/buttons.h`, `core/src/buttons.cpp`, `tests/test_buttons.cpp`, `firmware/components/device/keys.h`, `firmware/components/device/keys.cpp`
- Modify: `core/include/ui.h`, `core/src/ui.cpp`, `tests/test_ui.cpp`, `sim/main.cpp` (key D), `firmware/components/device/CMakeLists.txt`, `firmware/main/main.cpp`, `README.md`

**Interfaces:**
- Consumes: `Ui::play_day()` from Task 2, register facts from Task 1.
- Produces:
  ```cpp
  enum class Press : uint8_t { None, Short, Hold };
  class Button {  // 30 ms steady before a change counts
   public:
    Press update(bool down, uint32_t ms);  // Short on release. Hold at 700 ms, then every 500 ms
  };
  void Ui::set_asleep(bool asleep);  // asleep: update() draws nothing
  bool Ui::asleep() const;           // a touch or show() ends it
  void Ui::wake();                   // counts as a touch, for the night dimming
  // device/keys.h
  enum class Key : uint8_t { Power, Custom, Boot };
  struct KeyPress { Key key; Press press; };
  void keys_start();
  std::optional<KeyPress> keys_next();  // never waits
  ```

- [ ] **Step 1: Write the failing button tests**, in steps of 10 ms:
  - a press of 100 ms gives exactly one `Short`, at the release
  - a press of 20 ms gives nothing
  - a press of 1800 ms gives `Hold` at 700, 1200 and 1700 ms, and no `Short`
  - a key that is down at the first `update` gives nothing until it was released once
- [ ] **Step 2:** Run `tools/test.sh`, expected: build failure. Implement `Button`, expected: pass.
- [ ] **Step 3: Write the failing UI tests:**
  - `"asleep: the first touch only wakes"`: `set_asleep(true)`, tap the hill, then `asleep()` is false and `screen()` is Home.
  - `"asleep: a swipe or a long hold that starts in the dark only wakes"`: `screen()` stays Home after each.
  - `"asleep: nothing is drawn"`: `update` with another weather leaves the picture unchanged.
  - `"asleep: a screen from the program wakes the display"`: `show(Screen::Setup)` ends it.
  - `"wake resets the time since the last touch"`: `ms_since_touch()` is 0.
- [ ] **Step 4:** Implement in `Ui` and `Touch`, expected: pass.
- [ ] **Step 5:** Implement `keys.cpp`. A 10 ms `esp_timer` reads GPIO18 and GPIO0, both active low, and puts presses into a queue. A drawing frame takes 35 ms, so reading in the draw loop would miss short presses. The power chip remembers its key events, so `keys_next` reads them at most every 100 ms and clears them. Power has only `Short`.
- [ ] **Step 6:** Connect in `main.cpp`, in the `app_main` loop under `DisplayLock`:

| Key | Display on | Display off | Setup screen |
|-----|-----------|-------------|--------------|
| Power, Short | `set_asleep(true)` | `set_asleep(false)`, `wake()` | same as left |
| Boot, Short | `wake()`, `play_day()` | `set_asleep(false)`, `wake()` | nothing |
| Custom | Task 6 | Task 6 | nothing |

  The `app_main` loop waits 100 ms per round. Reduce this to 20 ms while the other work keeps its own timing. In `draw`, brightness is 0 while the display is asleep.
- [ ] **Step 7:** Flash. Expected in the log: no errors, normal frame rate. The owner checks Power, Boot, a wake by touch, and that the screen is really black.
- [ ] **Step 8:** Add the button table to `README.md`. Commit: `Use the power button for the display and the boot button for the playback`.

### Task 4: Sound choice and mixer

**Files:**
- Create: `core/include/soundscape.h`, `core/src/soundscape.cpp`, `core/include/mixer.h`, `core/src/mixer.cpp`, `tests/test_soundscape.cpp`, `tests/test_mixer.cpp`
- Modify: `core/include/policy.h`, `core/src/policy.cpp`

**Interfaces:**
- Produces:
  ```cpp
  bool is_night(int local_minute);  // policy.h, 22:00 to 07:00, also used by brightness_now
  // soundscape.h
  enum class Sound : uint8_t { None, Birds, Crickets, Wind, Rain, Thunder };
  struct SoundChoice { Sound sound; float level; };
  SoundChoice sound_for(Weather w, bool is_day);
  struct SoundSettings { bool on = false; uint8_t volume = 3; };  // volume 1 to 5
  class SoundSwitch {
   public:
    explicit SoundSwitch(SoundSettings s);
    void toggle(int64_t ms, bool night);
    void next_volume();  // 5 is followed by 1
    bool playing(int64_t ms, bool night) const;
    SoundSettings settings() const;
  };
  // mixer.h
  constexpr int kSampleRate = 22050;
  struct Clip { const uint8_t* data; size_t size; };  // header: int16 first value, uint8 step index, uint8 zero
  class Mixer {
   public:
    explicit Mixer(Clip (*clip_of)(Sound));
    void play(SoundChoice c);        // fades over 3 seconds. A change during a fade waits for its end
    void set_volume(int level);      // 1 to 5, moves to the new value within 50 ms
    void render(int16_t* out, size_t count);
    bool silent() const;             // nothing plays and no fade runs
  };
  ```

- [ ] **Step 1: Write the failing soundscape tests.** Every weather by day and night matches the table in the spec. `Snow` gives `Wind` with level .35, `Overcast` and `Fog` give `Wind` with 1. For `SoundSwitch`, with `kMin = 60000`:

```cpp
TEST_CASE("a night press plays for 30 minutes and keeps the day setting") {
  SoundSwitch s({true, 3});
  CHECK_FALSE(s.playing(0, true));
  s.toggle(0, true);
  CHECK(s.playing(29 * kMin, true));
  CHECK_FALSE(s.playing(30 * kMin, true));
  CHECK(s.settings().on);
  CHECK(s.playing(600 * kMin, false));  // the morning after
}
TEST_CASE("a second night press stops the sound") {
  SoundSwitch s({false, 3});
  s.toggle(0, true);
  s.toggle(1000, true);
  CHECK_FALSE(s.playing(1001, true));
  CHECK_FALSE(s.playing(600 * kMin, false));
}
TEST_CASE("a press after 07:00 stops a night sound that still runs") {
  SoundSwitch s({true, 3});
  s.toggle(0, true);
  s.toggle(10 * kMin, false);
  CHECK_FALSE(s.playing(10 * kMin, false));
  CHECK_FALSE(s.settings().on);
}
```

- [ ] **Step 2:** Run, expected: build failure. Implement, expected: pass. `brightness_now` tests stay unchanged.
- [ ] **Step 3: Write the failing mixer tests** with small clips that the test encodes itself:
  - the decoder returns a 440 Hz sine with an error below 3 percent of full scale
  - a clip loops without a step: across the joint, neighboring samples differ no more than elsewhere in the clip
  - a change of sound fades: after 1.5 seconds both sounds are present, after 3 seconds only the new one
  - three `play` calls within one fade end with the last sound, and no two neighboring samples differ by more than the clips themselves allow
  - `play({Sound::None, 0})` reaches exact zeros and `silent()`
  - two loud clips during a fade do not overflow
  - volume 1 is quieter than volume 5 by 24 dB, and each step is 6 dB
- [ ] **Step 4:** Implement, expected: pass, also in the sanitizer build `build-asan`. Commit: `Choose and mix the nature sounds`.

### Task 5: Recordings

**Files:**
- Create: `tools/make_sounds.py`, `core/include/sounds.h`, `core/src/sounds.cpp`, `core/assets/sounds/{birds,crickets,wind,rain,thunder}.adpcm`, `core/assets/sounds/SOURCES.md`, `tests/test_sounds.cpp`
- Modify: `core/CMakeLists.txt`, `sim/main.cpp`, `README.md` (license section)

**Interfaces:**
- Consumes: `Clip`, `Mixer`, `Sound` from Task 4.
- Produces: `Clip sound_clip(Sound s);` in `sounds.h`. An empty clip for `None`.

- [ ] **Step 1:** Find one CC0 recording for each sound. Start with "park ambiences" on OpenGameArt (birds, wind) and the CC0 filter on Freesound. Open each source page and read its license there. Write name, author, page, and license into `SOURCES.md`. If a site needs an account, take another source.
- [ ] **Step 2:** Write `make_sounds.py`. A table at its top holds `start` and `length` for each file. The tool does these steps in order:
  1. Convert to mono, 22,050 Hz.
  2. Remove tones below 150 Hz, because the speaker cannot play them.
  3. Blend the last second into the first, so that the loop has no gap.
  4. Set an equal loudness.
  5. Encode the loop twice and store the state after the first pass. The joint then has no step.
- [ ] **Step 3: Write the failing test** `"every sound has a clip that fits"`: each of the five clips is present, lasts 15 to 40 seconds, has a mean level within 6 dB of the others, and has no step at the joint. The sum is at most 1.3 MB.
- [ ] **Step 4:** Embed the files with `EMBED_FILES` in the ESP-IDF build. The Mac build reads them from the source folder. Run `tools/test.sh`, expected: pass.
- [ ] **Step 5:** In the simulator, S turns sound on or off and V changes the volume, through an SDL audio callback. The owner listens to all five sounds. Replace the ones the owner does not like.
- [ ] **Step 6:** Commit: `Add five nature recordings`.

### Task 6: Sound on the device

**Files:**
- Create: `firmware/components/device/speaker.h`, `firmware/components/device/speaker.cpp`
- Modify: `firmware/components/device/{CMakeLists.txt,storage.h,storage.cpp}`, `firmware/main/main.cpp`, `core/include/ui.h`, `core/src/ui.cpp`, `tests/test_ui.cpp`, `README.md`

**Interfaces:**
- Consumes: `SoundSwitch`, `Mixer`, `sound_for`, `sound_clip`, `keys_next`.
- Produces:
  ```cpp
  void speaker_play(SoundChoice c);   // starts the task at the first sound
  void speaker_volume(int level);
  bool load_sound(SoundSettings& out);
  bool save_sound(const SoundSettings& s);  // its own flash entry "sound", version 1
  void Ui::show_sound(bool on, int volume); // speaker sign with five bars in the center, 2 seconds
  ```

- [ ] **Step 1: Write the failing UI tests** `"sound sign: shows for two seconds"` (pixels in the center change, and are back 2 seconds later), `"sound sign: shows on every screen"`, and a golden picture for on, volume 3, and off. Implement, expected: pass.
- [ ] **Step 2:** Implement `speaker.cpp` with `bsp_audio_codec_speaker_init()`. One task on core 0 renders blocks of 512 samples. When `Mixer::silent()` is true, it closes the codec, so the amplifier is off and makes no noise.
- [ ] **Step 3:** Connect in `main.cpp`. Custom `Short` calls `toggle`, and `Hold` calls `next_volume`. If the display is on, both also call `show_sound` and `wake`. Once per second, the present weather, `sky_state`, and local time give the sound. Without a forecast or a valid time, it is `None`. Save three seconds after the last change, like the brightness.
- [ ] **Step 4:** Flash and read the log for 20 minutes with rain sound. Expected: at least 20 fps, forecasts still arrive, largest free internal block at least 20 KB, no sound gaps reported by the I2S driver.
- [ ] **Step 5:** The owner checks on the device: each sound, all five volume levels, a press with the display off, and that the setting survives a restart.
- [ ] **Step 6:** Complete the button table and the sound section in `README.md`. Commit: `Play nature sounds that match the weather`.

### Task 7: Final checks

- [ ] **Step 1:** Run `tools/test.sh` and the sanitizer build. Expected: all pass.
- [ ] **Step 2:** Measure storm with sound, playback, and playback with sound. Add a table to `docs/speed.md`. Expected: 20 fps or more in each.
- [ ] **Step 3:** The owner checks at 22:00 that sound stops and that a press then plays it. In the morning, the owner checks that it returns.
- [ ] **Step 4:** Remove "Sound" from the non-goals in `docs/superpowers/specs/2026-12-23-weather-station-design.md` and add a link to the new design. Commit: `Record the speed with sound`.
