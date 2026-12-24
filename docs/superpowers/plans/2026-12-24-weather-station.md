# Weather Station Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build an animated weather display for the Waveshare ESP32-S3-Touch-AMOLED-2.16 that shows the weather now and the next nine hours in a living landscape.

**Architecture:** Portable C++ in `core/` calculates the sky, reads the forecast, draws the scene, and builds the LVGL screens. The same code runs in a Mac simulator and on the board. ESP-IDF code in `firmware/` supplies the screen, touch, network, clock, and storage. The scene is one 480 × 480 RGB565 picture that an LVGL image widget shows, with LVGL text on top.

**Tech Stack:** C++17, LVGL 9.6.1, ESP-IDF v5.5.7, board package `waveshare/esp32_s3_touch_amoled_2_16` 2.0.2, cJSON, CMake, SDL2 (simulator), doctest (tests), Python 3 (asset tools).

**Spec:** `docs/superpowers/specs/2026-12-23-weather-station-design.md`. The visual reference is `docs/superpowers/specs/assets/home-screen-v2.html`, called "the mockup" below. The mockup's JavaScript is the source for palette values, coordinates, and motion speeds.

## Global Constraints

- ESP-IDF 5.5.5 or newer. The board package requires it, although the Waveshare page says 5.5.
- `core/` includes no ESP-IDF header and never reads a clock or a network. Time arrives as a parameter.
- All times are UTC seconds in `int64_t`. Temperatures are Celsius until the moment of display.
- Smallest text: 26 pixels. Typeface: Urbanist (open license).
- Speed: 30 frames per second is the target, 20 is the minimum in the storm scene, 15 on battery.
- The source code contains no password and no location.
- Lightning: one soft flash about every 7 seconds.
- The panel redraws only areas with an even start and an odd end coordinate. The board package handles this for LVGL.
- Comments in code explain a reason, not an action.

## Review Focus

1. A day with a clock change gives 23 or 25 hours, so seven days hold 167 or 169 hours. The reader accepts both. (Task 2)
2. A place with no sunrise or no sunset, such as Tromsø in December. The sky shows continuous night or day and nothing divides by zero. (Task 1)
3. A Wi-Fi name or password with spaces, quotes, `&`, `;` or non-English letters, and an open network without a password. Setup connects. (Task 11)
4. Long temperatures: "−40°" and "104°". The number stays inside the screen and clear of the clock. (Task 8)
5. The home router restarts, or the internet is lost for hours. The device reconnects alone and never shows an old value as current. (Tasks 8 and 12)

## File Structure

```text
core/                     portable code, also an ESP-IDF component
  include/astro.h         sun times, sky state, moon phase
  include/forecast.h      forecast data, reader, lookups
  include/hill.h          forecast hill shape
  include/gfx.h           anti-aliased drawing into RGB565
  include/scene.h         the landscape
  include/icons.h         weather icons
  include/policy.h        retry, dimming, frame rate, text shift
  include/app_state.h     Settings, AppState
  include/ui.h            LVGL screens and gestures
  src/*.cpp               one file per header, plus palette.cpp and ui_details.cpp
  assets/                 generated fonts and house pictures (C arrays)
sim/main.cpp              Mac window with time and weather keys
tests/                    doctest files, golden/ holds approved pictures
tools/                    export_house.py, make_fonts.sh
firmware/                 ESP-IDF project
  main/main.cpp           start order and main loop
  components/device/      display, clock chip, power chip, storage
  components/net/         Wi-Fi, setup page, forecast requests, internet time
CMakeLists.txt            host build (tests and simulator)
```

---

### Task 1: Host build and sky calculations

**Files:**
- Create: `CMakeLists.txt`, `core/CMakeLists.txt`, `core/include/astro.h`, `core/src/astro.cpp`
- Test: `tests/test_astro.cpp`

**Interfaces:**
- Produces, in namespace `astro`:

```cpp
struct SunTimes { int64_t rise, set; bool polar_day, polar_night; };
struct SkyState { float height; float arc; bool is_day; };
SunTimes sun_times(int64_t utc, double lat, double lon, int32_t utc_offset_s);  // local calendar day
SkyState sky_state(int64_t utc, double lat, double lon, int32_t utc_offset_s);
double   moon_phase(int64_t utc);         // 0 new, 0.25 first quarter, 0.5 full
double   moon_illumination(double phase); // 0..1
int64_t  next_full_moon(int64_t utc);
const char* phase_name(double phase);
```

`SkyState.arc` runs from 0 to 1 between rise and set by day, and between set and the next rise by night. `height` is `sin(pi * arc)` by day and `-sin(pi * arc)` by night, as in `sunE` in the mockup. On a polar day, `arc` runs from solar midnight to solar midnight and `height` is at least 0.05. On a polar night, `is_day` is false, `arc` runs from solar noon to solar noon, and `height` is at most -0.05.

- [ ] **Step 1: Create the host build.** C++17, `-Wall -Wextra -Werror` for project code, a static library `core`, and one test program `unit_tests` registered with CTest. Get doctest 2.4.12 with FetchContent. With `ESP_PLATFORM` set, `core/CMakeLists.txt` calls `idf_component_register`. Without it, the file calls `add_library`.

- [ ] **Step 2: Write the failing tests.** The moon dates are eclipses, so they do not depend on our formula.

```cpp
static double dist(double p, double q) { double d = std::fabs(p - q); return std::min(d, 1 - d); }

TEST_CASE("moon phase matches published eclipses") {
  CHECK(dist(astro::moon_phase(1712600460), 0.0) < 0.01);  // 2024-04-08 18:21 new
  CHECK(dist(astro::moon_phase(1741935300), 0.5) < 0.01);  // 2025-03-14 06:55 full
  CHECK(dist(astro::moon_phase(1757268540), 0.5) < 0.01);  // 2025-09-07 18:09 full
  CHECK(dist(astro::moon_phase(1786556220), 0.0) < 0.01);  // 2026-08-12 17:37 new
}
TEST_CASE("next full moon") {
  CHECK(std::llabs(astro::next_full_moon(1757268540 - 5 * 86400) - 1757268540) < 6 * 3600);
}
TEST_CASE("phase names and light") {
  CHECK(std::string(astro::phase_name(0.99)) == "New moon");
  CHECK(std::string(astro::phase_name(0.25)) == "First quarter");
  CHECK(std::string(astro::phase_name(0.62)) == "Waning gibbous");
  CHECK(astro::moon_illumination(0.5) == doctest::Approx(1.0));
}
TEST_CASE("London sun times") {
  auto s = astro::sun_times(1782043200, 51.5, -0.12, 3600);   // 2026-06-21
  CHECK(std::llabs(s.rise - 1782013380) < 240);
  CHECK(std::llabs(s.set - 1782073260) < 240);
  auto w = astro::sun_times(1797854400, 51.5, -0.12, 0);      // 2026-12-21
  CHECK(std::llabs(w.rise - 1797840240) < 240);
  CHECK(std::llabs(w.set - 1797868380) < 240);
}
TEST_CASE("polar places stay finite for the whole day") {
  CHECK(astro::sun_times(1782043200, 69.65, 18.96, 7200).polar_day);
  CHECK(astro::sun_times(1797854400, 69.65, 18.96, 3600).polar_night);
  for (int64_t base : {1782043200LL, 1797854400LL}) for (int h = 0; h < 24; ++h) {
    auto k = astro::sky_state(base + h * 3600, 69.65, 18.96, 3600);
    CHECK(std::isfinite(k.height)); CHECK(k.arc >= 0.f); CHECK(k.arc <= 1.f);
    CHECK(k.is_day == (base == 1782043200LL));
  }
}
TEST_CASE("sky after midnight belongs to the same night") {
  auto a = astro::sky_state(1797854400 + 11 * 3600, 51.5, -0.12, 0);  // 23:00
  auto b = astro::sky_state(1797854400 + 14 * 3600, 51.5, -0.12, 0);  // 02:00
  CHECK_FALSE(a.is_day); CHECK_FALSE(b.is_day); CHECK(b.arc > a.arc);
}
```

- [ ] **Step 3: Run the tests.** `cmake -B build && cmake --build build && ctest --test-dir build --output-on-failure`. Expected: the build fails because `astro.h` has no functions.

- [ ] **Step 4: Implement `astro.cpp`.** Sun times use the NOAA equations with a zenith of 90.833 degrees. The phase is the difference between the moon and sun ecliptic longitudes divided by 360. The average cycle alone is up to 14 hours wrong, so use the main periodic terms from Meeus. For the moon: 6.289 sin M', 1.274 sin(2D − M'), 0.658 sin 2D, 0.214 sin 2M', −0.186 sin M. For the sun: 1.915 sin M. `next_full_moon` steps by one hour, then halves the interval until it is below one minute.

- [ ] **Step 5: Run the tests again.** Expected: all pass.

- [ ] **Step 6: Commit.** `git add CMakeLists.txt core tests && git commit -m "Add sun and moon calculations"`

---

### Task 2: Forecast reader and hill shape

**Files:**
- Create: `core/include/forecast.h`, `core/src/forecast.cpp`, `core/include/hill.h`, `core/src/hill.cpp`
- Test: `tests/test_forecast.cpp`, `tests/test_hill.cpp`, `tests/data/forecast.json`

**Interfaces:**

```cpp
enum class Weather : uint8_t { Clear, Cloudy, Fog, Rain, Snow, Storm };
struct Hour { int64_t t; float temp_c; float wind_kmh; uint8_t rain_pct; Weather weather; };
struct Day  { int64_t t; float hi_c, lo_c; uint8_t rain_pct; Weather weather; };
struct Forecast {
  int64_t fetched_at; int32_t utc_offset_s; Hour current;
  std::array<Hour, 170> hours; uint16_t hour_count;
  std::array<Day, 7> days;     uint8_t day_count;
};
Weather weather_from_wmo(int code);
bool parse_forecast(std::string_view json, int64_t fetched_at, Forecast& out);
std::optional<Hour> forecast_at(const Forecast&, int64_t t);  // interpolates temperature and wind
std::optional<Hour> forecast_now(const Forecast&, int64_t t); // current reading for 60 min, then forecast_at

class Hill {                                      // hill.h
 public:
  static constexpr float kNowX = 62, kPxPerHour = 39;
  static Hill build(const Forecast* f, int64_t now);  // null gives a flat hill at y = 351
  float y(float x) const;                             // 320..382
};
```

`Forecast` is about 4 KB with no pointers, so later tasks store it in flash as one block.

- [ ] **Step 1: Save a test reply.** Store one real reply for London (latitude 51.5, longitude -0.12) in `tests/data/forecast.json`. Request: `https://api.open-meteo.com/v1/forecast?latitude=51.5&longitude=-0.12&current=temperature_2m,weather_code,wind_speed_10m&hourly=temperature_2m,weather_code,precipitation_probability,wind_speed_10m&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max&forecast_days=7&timezone=auto&timeformat=unixtime`.

- [ ] **Step 2: Write the failing tests.** Build the variants in code with a helper `make_json(int hours)` that gives hour `i` a temperature of `i`.

| Test | Assertion |
|------|-----------|
| `real reply` | `parse_forecast` is true, `hour_count == 168`, `day_count == 7` |
| `clock change` | `make_json(167)` and `make_json(169)` both parse with that `hour_count` |
| `wmo codes` | Clear: 0, 1. Cloudy: 2, 3, and the unknown code 42. Fog: 45, 48. Rain: 51, 61, 67, 80, 82. Snow: 71, 77, 85, 86. Storm: 95, 99 |
| `damaged reply` | empty text, `{}`, half of the real reply, and arrays of different lengths all return false and leave `out` unchanged |
| `null at the end` | a null temperature at hour 100 gives `hour_count == 100` |
| `null rain chance` | becomes 0 |
| `interpolation` | halfway between hours 3 and 4 gives 3.5, weather comes from hour 3 |
| `outside the range` | before the first hour and after the last hour give `nullopt` |
| `current reading` | used at +59 minutes, not used at +61 minutes |
| `flat hill` | equal temperatures give the same `y` at every x from 0 to 480 |
| `small change` | a rise of 1 °C over the window changes `y` by at most 62 / 6 + 0.5 pixels |
| `large change` | a rise of 20 °C stays inside 320..382 and is higher (smaller y) at x = 413 than at x = 62 |
| `level ground` | `y(x)` is constant for x from 20 to 112 |
| `short forecast` | a forecast that ends in 4 hours gives finite values up to x = 480 |

- [ ] **Step 3: Run the tests.** Expected: the build fails.

- [ ] **Step 4: Implement.** Use cJSON (FetchContent v1.7.19 on the host, component `json` on the board). Write into a local `Forecast` and copy it to `out` only on success. The hill uses hours -1 to +11. With `range = max(hi - lo, 6)` and `lo2 = (hi + lo - range) / 2`, the height is `382 - (T - lo2) / range * 62`. From x = 112 to 172, blend from the level at "now" to the curve with `m*m*(3-2*m)`, as in the mockup. After the last forecast hour, repeat its temperature.

- [ ] **Step 5: Run the tests.** Expected: all pass.

- [ ] **Step 6: Commit.** `git commit -m "Add forecast reader and hill shape"`

---

### Task 3: Drawing library

**Files:**
- Create: `core/include/gfx.h`, `core/src/gfx.cpp`
- Test: `tests/test_gfx.cpp`

**Interfaces:**

```cpp
struct Rgb { uint8_t r, g, b; };
Rgb mix(Rgb a, Rgb b, float f);
struct Point { float x, y; };
struct Sprite { const uint16_t* rgb565; const uint8_t* alpha; int w, h; };  // same layout as LVGL RGB565A8

class Canvas {
 public:
  Canvas(uint16_t* pixels, int w, int h);           // native byte order
  void vertical_gradient(int y0, int y1, std::initializer_list<std::pair<float, Rgb>> stops);
  void fill_below(const float* top_y, Rgb top, Rgb bottom, int grad_y0, int grad_y1); // one y per column
  void circle(float cx, float cy, float r, Rgb c, uint8_t alpha = 255);
  void polygon(const Point* p, int n, Rgb c, uint8_t alpha = 255);  // up to 40 points
  void line(Point a, Point b, float width, Rgb c, uint8_t alpha = 255);  // round ends
  void glow(float cx, float cy, float r0, float r1, Rgb c, uint8_t alpha);  // fades to 0 at r1
  void sprite(const Sprite&, int x, int y, uint8_t alpha = 255);
  void moon(float cx, float cy, float r, double phase, bool mirrored, Rgb lit, uint8_t dark_alpha);
};
```

- [ ] **Step 1: Write the failing tests.** Place a guard band of 0xBEEF before and after the pixel memory in every test.

| Test | Assertion |
|------|-----------|
| `clipping` | every function called with shapes at -500, at 980, and across each edge leaves the guards unchanged |
| `circle area` | r = 20 white on black: the sum of brightness is within 1 percent of pi * 400 |
| `soft edge` | the same circle has at least 40 pixels that are neither black nor white |
| `gradient has no wide bands` | #1f74d4 to #62b4ee over 280 rows: no two neighboring rows are identical for more than 2 rows |
| `sprite alpha` | alpha 0 changes nothing, alpha 255 copies the source exactly |
| `moon light` | the lit share of the disc is within 0.03 of `moon_illumination` for phases 0.1, 0.25, 0.5, 0.75 and 0.9 |
| `moon side` | phase 0.25 is lit on the right. With `mirrored`, it is lit on the left |

- [ ] **Step 2: Run the tests.** Expected: the build fails.

- [ ] **Step 3: Implement `gfx.cpp`.** Work row by row with 16.16 fixed-point numbers. Edges use pixel coverage. Gradients and glows use a 4 × 4 ordered (Bayer) dither before the change to RGB565, because plain rounding shows bands. Do not allocate memory in any drawing function.

- [ ] **Step 4: Run the tests with the address sanitizer.** `cmake -B build-asan -DCMAKE_CXX_FLAGS=-fsanitize=address,undefined && cmake --build build-asan && ctest --test-dir build-asan`. Expected: all pass with no report.

- [ ] **Step 5: Commit.** `git commit -m "Add RGB565 drawing library"`

---

### Task 4: Landscape scene and simulator

**Files:**
- Create: `core/include/scene.h`, `core/src/scene.cpp`, `core/src/palette.cpp`, `core/include/icons.h`, `core/src/icons.cpp`, `sim/main.cpp`
- Test: `tests/test_scene.cpp`, `tests/golden/*.ppm`

**Interfaces:**

```cpp
struct SceneInput {
  astro::SkyState sky; double moon_phase; bool southern;
  Weather weather, previous; float fade;     // fade 0 = previous, 1 = weather
  uint32_t anim_ms; const Hill* hill;
};
struct ScenePalette { Rgb sky_top, sky_mid, sky_low, hill[4]; float night; };
ScenePalette scene_palette(float sun_height, Weather w);      // palette.cpp
class Scene {
 public:
  explicit Scene(uint16_t* frame);           // 480 x 480
  void render(const SceneInput& in);
};
void draw_icon(Canvas&, Weather, bool day, double moon_phase, bool southern, float cx, float cy, float scale);
```

- [ ] **Step 1: Write the failing tests.**

| Test | Assertion |
|------|-----------|
| `palette keys` | height 0.5, Clear gives sky_top #1f74d4 and sky_low #cfeef2. Height -0.4 gives sky_top #0a1038 |
| `palette is continuous` | from -1 to 1 in steps of 0.01, no color channel jumps by more than 12 |
| `sun is hidden in rain` | Rain and Storm frames at arc 0.5 have no pixel within 20 of #ffd34d per channel |
| `same input, same picture` | two renders with the same `SceneInput` are identical |
| `fade ends match` | `fade = 1` equals a frame with `previous == weather` |
| `flash` | render 14 s of Storm at 30 fps. The average brightness rises by more than 10 percent in exactly 2 separate groups of frames |
| `golden` | 14 frames. Clear by day at arc 0.05, 0.3 and 0.95. Clear at night with phases 0.1, 0.25 and 0.5. Cloudy, Fog, Rain and Snow, each by day and by night. Average difference from the approved picture is below 1.5 per channel |

- [ ] **Step 2: Run the tests.** Expected: the build fails.

- [ ] **Step 3: Implement the scene.** Draw in the order of `scene()` in the mockup, mode C: sky, stars, shooting star, sun or moon, clouds, lightning, far hills, forest, mist, front hill, house, rain or snow. Copy `PAL`, `GREY`, `stars`, `drops`, `CL`, and the hill formulas from the mockup. Leave the house out here. During a fade, mix the two palettes, and change the opacity of clouds, rain, and snow. Draw the sky without stars and the two far hills into a second buffer. Redraw that buffer only during a fade or after the sun height changes by 0.002. This is the first speed measure from the spec, and it costs little code at this point.

- [ ] **Step 4: Build the simulator.** LVGL 9.6.1 with its SDL driver, a 480 × 480 window at zoom 2. The left and right keys change the time by 15 minutes. Keys 1 to 6 select the weather. M adds one day, P plays a full day in 30 seconds, and S saves `frame.ppm`. Run `build/sim`.

- [ ] **Step 5: Approve the pictures.** Compare each golden frame with the mockup at the same moment. Show the owner one sheet with all 14 frames. The owner approves them before the commit.

- [ ] **Step 6: Run all tests.** Expected: all pass.

- [ ] **Step 7: Commit.** `git commit -m "Add animated landscape and Mac simulator"`

---

### Task 5: Board start and speed gate

This task needs the board, connected by USB. If the board is not available, continue with Tasks 6 to 9 and return here before Task 10.

**Files:**
- Create: `firmware/CMakeLists.txt`, `firmware/sdkconfig.defaults`, `firmware/partitions.csv`, `firmware/main/CMakeLists.txt`, `firmware/main/idf_component.yml`, `firmware/main/main.cpp`, `firmware/components/device/display.{h,cpp}`
- Create: `docs/speed.md`

**Interfaces:**
- Produces:

```cpp
namespace device {
lv_display_t* display_start();                 // board package, LVGL running
void display_brightness(int percent);          // bsp_display_brightness_set
struct FrameStats { float fps, render_ms, flush_ms; };
FrameStats frame_stats();                      // average of the last 5 seconds
}
```

- [ ] **Step 1: Install the toolkit.** The owner wants the toolkit inside the project, ignored by git. Make a shallow clone of ESP-IDF v5.5.7 with shallow submodules in `esp/esp-idf`. Set `IDF_TOOLS_PATH` to `<project>/esp/tools`, so that the compilers do not go to `~/.espressif`. Run `./install.sh esp32s3`. In each terminal, set the same variable and run `. esp/esp-idf/export.sh`. Expected: `idf.py --version` shows v5.5.7.

- [ ] **Step 2: Create the firmware project.** Start from the memory and flash values in Waveshare's example `examples/esp-idf/02_lvgl_demo_v9/sdkconfig.defaults`: 240 MHz, octal PSRAM at 80 MHz, 64 KB data cache, `CONFIG_COMPILER_OPTIMIZATION_PERF`. Leave out all LVGL demos. Partitions: `nvs` 64 KB, `phy_init` 4 KB, `factory` 8 MB. Pin the board package to 2.0.2 and LVGL to 9.6.1.

- [ ] **Step 3: Show the storm.** `main.cpp` renders the Storm scene at night on core 1 into a PSRAM buffer, and shows it through an `lv_image`. It prints `FrameStats` every 5 seconds. Run `idf.py -C firmware flash monitor`. Expected: the picture has correct colors and direction, without torn lines.

- [ ] **Step 4: Measure all six scenes for 60 seconds each.** Write the results to `docs/speed.md`.

- [ ] **Step 5: Decide.** If Storm reaches 20 fps or more, continue. If it does not, apply the spec's measures in this order, one at a time, and measure after each: cloud pictures without live shadows, redraw of changed areas only, fewer drops and flakes. Read the ESP-IDF and LVGL documentation before you change memory placement or use the processor's vector instructions. If Storm is still below 20 fps after all measures, stop and tell the owner the numbers.

- [ ] **Step 6: Commit.** `git commit -m "Run the scene on the board and record speed"`

---

### Task 6: House pictures

**Files:**
- Create: `tools/export_house.py`, `core/assets/house.h`, `core/assets/house.cpp`
- Modify: `core/src/scene.cpp`
- Test: `tests/test_scene.cpp`

**Interfaces:**
- Produces: `extern const Sprite kHouseDay, kHouseNight, kHouseSnowDay, kHouseSnowNight;` Each is 144 × 96 pixels. Pixel (72, 84) is the ground point, which goes to x = 66, y = `hill.y(66) - 1`.

- [ ] **Step 1: Write the failing test.** `house is visible`: with the same input, the pixels in the area x 20..112, y `hill.y(66)-60`..`hill.y(66)` contain roof color (within 24 of #b8473a) by day, and window color (within 24 of #ffd778) at night. In snow by day they contain no roof color above the eaves.

- [ ] **Step 2: Run it.** Expected: FAIL.

- [ ] **Step 3: Write the export tool.** It opens a page in headless Chrome with the `house()` function from the mockup. The page draws the house at scale 1.12 on a transparent canvas, without the smoke. The tool reads the pixels. It writes RGB565A8 arrays. `near` is the front hill color at heights 0.5 and -0.4.

- [ ] **Step 4: Draw the house.** Draw the day picture, then the night picture with alpha `night * 255`. Draw the smoke live as six circles with the mockup's values. During a fade to or from snow, blend the snow pictures in the same way.

- [ ] **Step 5: Run the tests, update the golden pictures, and show the owner the new sheet.** Expected: all pass after approval.

- [ ] **Step 6: Commit.** `git commit -m "Add farmhouse to the scene"`

---

### Task 7: Behavior rules

**Files:**
- Create: `core/include/policy.h`, `core/src/policy.cpp`, `core/include/app_state.h`
- Test: `tests/test_policy.cpp`

**Interfaces:**

```cpp
// app_state.h
struct Settings { char city[64]; double lat, lon; bool fahrenheit, clock_24h; uint8_t brightness; };
enum class Link : uint8_t { Connecting, Online, Offline };
struct AppState {
  Settings settings; const Forecast* forecast; bool time_valid; Link link;
  bool on_battery; uint8_t battery_pct;
};
// policy.h
int  refresh_delay_s(int failures_in_a_row);
int  brightness_now(int local_minute, uint32_t ms_since_touch, int normal_pct);
int  frame_interval_ms(bool on_battery);
Point text_shift(int64_t utc);                                  // each axis -2..2
std::string age_label(int64_t fetched_at, int64_t now);         // "" below 2 h, then "Updated 5 h ago"
std::string format_temp(float celsius, bool fahrenheit);        // "−4°", never "−0°"
std::string format_time(int64_t utc, int32_t offset_s, bool clock_24h);  // "09:05" or "9:05 AM"
std::string format_hour(int64_t utc, int32_t offset_s, bool clock_24h);  // "15:00" or "3 PM"
```

- [ ] **Step 1: Write the failing tests.**

| Function | Assertions |
|----------|------------|
| `refresh_delay_s` | 0 → 900, 1 → 60, 2 → 120, 3 → 240, 4 → 480, 5 → 900, 100 → 900 |
| `brightness_now` | 21:59 → normal. 22:00 → 10. 06:59 → 10. 07:00 → normal. 23:00 with a touch 14.9 s ago → normal, 15.1 s ago → 10. Normal 5 at 23:00 → 5 |
| `frame_interval_ms` | false → 33, true → 66 |
| `text_shift` | constant within 3 minutes, visits at least 9 positions in one hour, stays inside -2..2 |
| `age_label` | 1 h 59 min → "". 2 h → "Updated 2 h ago". 26 h → "Updated 1 day ago". 50 h → "Updated 2 days ago" |
| `format_temp` | -0.4 °C → "0°", -4 °C → "−4°" with U+2212, 40 °C as Fahrenheit → "104°" |
| `format_time` | midnight → "00:00" and "12:00 AM", noon → "12:00 PM", offset 19800 s works |

- [ ] **Step 2: Run them.** Expected: the build fails.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run them.** Expected: all pass.
- [ ] **Step 5: Commit.** `git commit -m "Add refresh, dimming and format rules"`

---

### Task 8: Home screen

**Files:**
- Create: `core/include/ui.h`, `core/src/ui.cpp`, `tools/make_fonts.sh`, `core/assets/font_urbanist_{26,32,128}.c`
- Modify: `sim/main.cpp`
- Test: `tests/test_ui.cpp`

**Interfaces:**

```cpp
enum class Screen : uint8_t { Home, SunMoon, Hourly, Week, Settings, Setup };
struct UiActions { std::function<void(uint8_t)> set_brightness; std::function<void()> start_setup; };
class Ui {
 public:
  Ui(lv_obj_t* root, uint16_t* frame, UiActions actions);
  void update(const AppState& s, int64_t utc, uint32_t anim_ms);  // once per frame
  void show(Screen s);
  Screen screen() const;
  uint32_t ms_since_touch() const;
};
```

- [ ] **Step 1: Create the fonts.** Use `lv_font_conv`. The file with 128 pixels holds only digits, "−" and "°". The other two hold U+0020 to U+007E, "°" and "−". Weights: 400 for 128, 600 for the others.

- [ ] **Step 2: Write the failing tests.** They use an LVGL display without a window.

| Test | Assertion |
|------|-----------|
| `long temperatures` | for "−40°", "104°" and "−104°", the temperature label is inside x 24..456 and does not overlap the clock label in both time formats |
| `hour labels` | "Now" and three labels at x = 62, 179, 296, 413, all inside the screen with 12-hour text |
| `no forecast` | the temperature shows "--", the message is "No connection", and the hill is flat |
| `forecast ended` | a forecast that ended 1 hour ago gives the same result |
| `old forecast` | 5 hours old gives the text "Updated 5 h ago" and a normal temperature |
| `no time` | `time_valid = false` shows "Getting the time", and the scene is not drawn |
| `battery` | the battery icon is visible with `on_battery` true and hidden with false |
| `golden` | four full home screens match the approved pictures |

- [ ] **Step 3: Run them.** Expected: the build fails.

- [ ] **Step 4: Implement the home screen.** Positions come from `draw()` in the mockup, mode C. The temperature starts at x = 30 with its baseline at y = 136. The clock ends at x = 448. Icons stand 30 pixels above the hill, and temperatures 38 pixels below its edge. If the temperature text is wider than 230 pixels, move the sun and moon arc right by the difference, up to 40 pixels. Add `float arc_shift` to `SceneInput` for this. A weather change starts a fade of 2 seconds. Apply `text_shift` to the text layer only.

- [ ] **Step 5: Run the tests, then show the owner the four screens.** Expected: all pass after approval.

- [ ] **Step 6: Commit.** `git commit -m "Add home screen"`

---

### Task 9: Detail screens, settings and gestures

**Files:**
- Create: `core/src/ui_details.cpp`
- Modify: `core/src/ui.cpp`, `sim/main.cpp`
- Test: `tests/test_ui.cpp`

**Interfaces:**
- Consumes: `Ui`, `Screen`, `UiActions` from Task 8.
- Produces: no new names.

- [ ] **Step 1: Write the failing tests.** Send touches through an LVGL input device in the test.

| Test | Assertion |
|------|-----------|
| `tap the sky` | tap at (240, 150) → `SunMoon` |
| `tap the hill` | tap at (240, `hill.y(240)` + 30) → `Hourly` |
| `swipe up` | → `Week`, and a swipe down → `Home` |
| `hold` | 3.0 s → `Settings`, and the release does not count as a tap. 2.5 s → no change |
| `return` | 30 s without a touch → `Home`. A touch at 29 s restarts the time |
| `dimmed screen` | the first tap at 23:00 while dimmed only restores the brightness and keeps `Home` |
| `short forecast` | `Hourly` with 5 hours left shows 5 columns, and `Week` with 3 days shows 3 rows |
| `no forecast` | `Hourly` and `Week` show "No forecast yet. It appears after the device connects." |
| `polar night` | `SunMoon` shows "The sun does not rise today" |

- [ ] **Step 2: Run them.** Expected: FAIL.

- [ ] **Step 3: Implement the screens.** Each one is a dark translucent layer (#0c183a at 70 percent) over the live scene, with 26 and 32 pixel text.
  - Sun and moon: the moon at 70 pixels radius, phase name, "Illumination 65%", "Sunrise 06:42", "Sunset 19:18", "Next full moon 24 Jan".
  - Hourly: 24 columns with 5 visible: hour, icon, temperature, rain chance, wind. Wind is in km/h for Celsius and mph for Fahrenheit.
  - Week: seven rows with day name, icon, high, low. Rows are 60 pixels high.
  - Settings: a brightness slider (10 to 100), "Set up again" with a second tap to confirm, and the city, network state, and version.

- [ ] **Step 4: Run the tests, then let the owner use the simulator with a mouse.** The spec promises this before the layout is final. Expected: all pass after approval.

- [ ] **Step 5: Commit.** `git commit -m "Add detail screens, settings and gestures"`

---

### Task 10: Storage, clock chip and power chip

**Files:**
- Create: `firmware/components/device/{storage,rtc,power}.{h,cpp}`, `firmware/components/device/CMakeLists.txt`
- Test: `firmware/components/device/test_apps/` with Unity, run on the board

**Interfaces:**

```cpp
namespace device {
bool load_settings(Settings&);  bool save_settings(const Settings&);  void clear_settings();
bool load_forecast(Forecast&);  bool save_forecast(const Forecast&, int64_t now);  // at most once per hour
std::optional<int64_t> rtc_read();  void rtc_write(int64_t utc);
struct Power { bool on_battery; uint8_t pct; };
Power power_read();
}
```

- [ ] **Step 1: Write the board tests.** Settings survive a save and load. A stored block with a wrong version number or checksum loads as false. A second `save_forecast` within one hour does not write. `rtc_write` then `rtc_read` differ by at most 1 second. If the chip's oscillator-stop flag is set, `rtc_read` gives `nullopt`.
- [ ] **Step 2: Run them.** `idf.py -C firmware/components/device/test_apps flash monitor`. Expected: FAIL.
- [ ] **Step 3: Implement.** Store each block in NVS with a header `{uint16_t version; uint32_t crc32;}`. Use the I2C bus from `bsp_i2c_get_handle()`. The clock chip PCF85063 is at address 0x51. The power chip AXP2101 is at address 0x34. Take the register numbers from the two data sheets, not from memory.
- [ ] **Step 4: Run them.** Expected: all pass. Then remove the USB cable with a battery connected, and make sure that `on_battery` changes within 5 seconds.
- [ ] **Step 5: Commit.** `git commit -m "Add storage, clock and power drivers"`

---

### Task 11: Wi-Fi and setup page

**Files:**
- Create: `firmware/components/net/{wifi,portal,dns}.{h,cpp}`, `firmware/components/net/setup.html`, `core/include/text_escape.h`, `core/src/text_escape.cpp`
- Modify: `core/src/ui.cpp` (Setup screen with `lv_qrcode`)
- Test: `tests/test_escape.cpp`, manual list below

**Interfaces:**

```cpp
std::string url_encode(std::string_view utf8);                       // text_escape.h
std::string wifi_qr(std::string_view ssid, std::string_view password);
namespace net {
void wifi_start();                  // stored network, reconnects without a limit
Link link();
struct SetupInfo { std::string ssid, password; };
SetupInfo portal_start();           // access point and station at the same time
bool portal_finished(Settings& out);
}
```

Page requests: `GET /` page, `GET /api/networks`, `POST /api/wifi {ssid,password}`, `GET /api/wifi` with `connecting`, `ok`, `wrong_password` or `not_found`, `GET /api/cities?q=`, `POST /api/finish {city,lat,lon,fahrenheit,clock_24h}`.

- [ ] **Step 1: Write the failing host tests.** `url_encode("São Paulo") == "S%C3%A3o%20Paulo"`. `wifi_qr("My;Net", "a:b\\c\"d") == "WIFI:T:WPA;S:My\\;Net;P:a\\:b\\\\c\\\"d;;"`.
- [ ] **Step 2: Run them, implement the two functions, and run them again.** Expected: FAIL, then PASS.
- [ ] **Step 3: Implement the network part.** The temporary network is `Weather-XXXX` with WPA2. Its password has 10 random letters and digits from `esp_random` and is new at each start. A small DNS server answers every name with the device address, so the phone opens the page alone. Request bodies above 1 KB are refused. Never print a password to the log. The device keeps the temporary network until `POST /api/finish` succeeds.
- [ ] **Step 4: Write the setup page.** One file below 20 KB without outside resources, with three steps: Wi-Fi, city, units. The device sends the city search to `https://geocoding-api.open-meteo.com/v1/search?name=<q>&count=6&language=en`, because the phone has no internet on the temporary network. Error text: "That password did not work. Check it and try again." and "No city found. Check the spelling."
- [ ] **Step 5: Test on the board with an iPhone or Android phone.**
  - Normal WPA2 network.
  - Wrong password first, then the correct one.
  - A phone hotspot named `Tom & Zoë's "5G"; test` with the password `a b&c"d;e'f`.
  - An open network without a password.
  - Power loss in the middle of setup. Setup starts again.
- [ ] **Step 6: Commit.** `git commit -m "Add phone setup"`

---

### Task 12: Internet time and forecast requests

**Files:**
- Create: `firmware/components/net/{fetch,timesync}.{h,cpp}`
- Test: manual list below

**Interfaces:**

```cpp
namespace net {
void time_start(std::function<void(int64_t utc)> on_sync);  // pool.ntp.org, repeats each hour
void fetch_start(const Settings&, std::function<void(const Forecast&)> on_forecast);  // task on core 0
void fetch_now();
}
```

- [ ] **Step 1: Implement the request task.** Use `esp_http_client` with `esp_crt_bundle_attach`, a timeout of 15 seconds, and a reply limit of 32 KB. Use the URL from Task 2 with the stored coordinates rounded to two decimal places. Do not request before the time is valid, because certificate checks need it. The wait between requests is `refresh_delay_s(failures)`. A return of the network connection triggers `fetch_now()`.
- [ ] **Step 2: Test on the board.** Watch the log and the screen.
  - Normal operation for 1 hour gives 4 or 5 requests.
  - Turn the router off for 20 minutes, then on. The device reconnects and requests a forecast within 2 minutes, without a touch.
  - Block the internet but keep Wi-Fi. The waits are 1, 2, 4, 8, then 15 minutes.
  - Set the forecast address to a host with a wrong certificate in a test build. The request fails and the old forecast stays.
- [ ] **Step 3: Commit.** `git commit -m "Add internet time and forecast requests"`

---

### Task 13: Complete device

**Files:**
- Modify: `firmware/main/main.cpp`
- Create: `README.md`

**Interfaces:**
- Consumes: all functions above.

- [ ] **Step 1: Connect the parts.** Start order: storage, display, clock chip, stored forecast, UI, power, Wi-Fi or setup, time, forecast. If no settings are stored, show the Setup screen. Core 1 draws. Core 0 runs the network. The network hands a new `Forecast` to the drawing task through a FreeRTOS queue, so the two never share a changing object. Read the power chip every 2 seconds. Apply `brightness_now` once per second and `frame_interval_ms` to the LVGL timer. After each internet time update, write the clock chip.
- [ ] **Step 2: Add safety checks.** Enable the task watchdog for the drawing task with 10 seconds. Log the free memory every 10 minutes.
- [ ] **Step 3: Run the acceptance list from the spec, and write each result in the README.**
  - The home screen matches the mockup. The owner decides.
  - The owner reads the temperature and the next hours from the normal desk position.
  - Storm runs at 20 fps or more with the network active.
  - A restart without internet shows the stored forecast.
  - The screen dims at 22:00, and a touch restores it for 15 seconds.
  - 24 hours of operation without a restart, with one router restart. The free memory after 24 hours is within 5 percent of the value after 1 hour.
- [ ] **Step 4: Write the README.** Contents: what the device is, how to run the simulator, how to flash the board, how to set it up, and the test results. Add the credit "Weather data by Open-Meteo.com", which its license requires. Put the same credit on the Settings screen.
- [ ] **Step 5: Commit.** `git commit -m "Complete weather station"`
