# Weather station design

Date: 2026-12-23
Status: approved on 2026-12-24
Visual reference: `assets/home-screen-v2.html` in this directory. Open it in a browser.

Items marked "(call)" are the designer's decisions, not statements from the owner. The owner can change any of them.

## Intent

The owner wants a beautiful weather display for the Waveshare ESP32-S3-Touch-AMOLED-2.16. It stands on a work desk next to the monitor, in the master bedroom. It sometimes moves to another room.

In the first two seconds, it answers two questions: what is the weather now, and what comes during the day. A touch opens the details.

The sky follows the real date and time. It shows the sun by day and the moon in its true phase by night.

## Goals

- Show the current temperature and the next nine hours without a touch.
- Show a flat, illustrated landscape that changes with the time, the weather, and the moon phase.
- Move smoothly: 30 frames per second is the target, and 20 is the minimum in the heaviest scene (call).
- Stay useful without an internet connection.

## Non-goals

- Room temperature or humidity. Waveshare's documentation lists no sensor for them on this board.
- More than one city.
- Voice control and weather alerts (call). Sound came later, in [its own design](2026-12-27-buttons-and-sound-design.md).
- A phone app or a cloud account (call).

## Anti-goals

- A dense dashboard with a landscape behind it. The landscape is the display.
- Animation that stutters.
- A bright screen in a dark bedroom.
- Text that the owner cannot read from a normal desk distance.

## Hardware facts

| Part | Value |
|------|-------|
| Screen | 480 × 480 AMOLED, 600 cd/m², CO5300 driver, QSPI connection |
| Touch | CST9220, capacitive |
| Processor | ESP32-S3R8, two cores, 240 MHz |
| Memory | 8 MB PSRAM, 16 MB flash |
| Clock chip | PCF85063 |
| Power chip | AXP2101, with a connector for a 3.7 V battery |
| Wi-Fi | 2.4 GHz only |

One full frame at 16 bits per pixel is 460,800 bytes. If the panel is a square with a 2.16 inch diagonal, it is about 39 mm wide. Text of 26 pixels is then about 2 mm tall, so 26 pixels is the smallest text size (call).

## Approaches

The owner chose approach 1.

1. **C++ with ESP-IDF and LVGL 9.** It gives the best control of memory and drawing speed. Waveshare has a working example. The setup takes more effort than Arduino.
2. **Arduino with LVGL 8.4.** It is quick to start. Waveshare's Arduino examples do not compile with LVGL 9, and there is less control of drawing speed.
3. **Rust.** It finds many memory errors early. No Waveshare example in Rust was found for this board, so the screen, touch, and power drivers are extra work.

## Home screen

```text
+--------------------------------+
| 23°                      10:00 |
|          (sun or moon)         |
|    cloud            cloud      |
|  mountains, forest             |
|  [house]  sun   cloud   rain   |
| __________25°____26°____24°__  |
|  Now     13:00  16:00  19:00   |
+--------------------------------+
```

The front hill is the forecast. Its height follows the temperature of the next hours. The house marks the present moment. Icons and temperatures stand at 3, 6, and 9 hours from now. The hours stand on a light, see-through strip that reaches the side and bottom edges, because the glass has round corners. A dark strip cannot be seen at night.

The hill uses a temperature range of at least 6 °C (call). Without this limit, a change of one degree looks like a mountain. The ground under the house stays level.

### Sky

- The height of the sun sets all colors. The palette in the mockup is the reference.
- The sun moves along an arc between the real sunrise and sunset.
- The moon moves along a similar arc between sunset and sunrise. The phase comes from the date and needs no internet.
- The moon always shows on a clear night (call). The real moon is often below the horizon, but the owner wants to see it at a glance.
- If the city is south of the equator, the lit side of the moon is mirrored (call).

### Weather scenes

| Scene | Forecast codes (WMO) | Motion |
|-------|----------------------|--------|
| Clear | 0, 1 | Turning sun rays, or stars and a rare shooting star |
| Cloudy | 2 | More clouds, slow drift |
| Overcast | 3 | Gray sky full of clouds, hidden sun and moon |
| Fog | 45, 48 | Pale bands that move sideways |
| Rain | 51 to 67, 80 to 82 | Rain, hidden sun and moon |
| Snow | 71 to 77, 85, 86 | Snowflakes, white roof and hills |
| Storm | 95 to 99 | Rain, dark clouds, short lightning |

Scene changes fade over about two seconds (call). Lightning is one soft flash about every seven seconds, and never a rapid flicker (call).

### House

The house is the farmhouse from the mockup: plank walls, roof tiles, brick chimney with smoke, shutters, porch, and bushes. The windows glow at night. The roof and bushes are white in snow. The house is stored as pictures for day, night, and snow. Only the smoke is drawn live (call).

## Touch

| Gesture | Result |
|---------|--------|
| Tap the sky | Sun and moon: sunrise, sunset, phase name, illumination, next full moon |
| Tap the hill | Hourly: temperature, chance of rain, and wind for 24 hours. Swipe sideways to move in time |
| Swipe up | Seven days: weather icon, high, and low |
| Swipe down or tap the background | Back to the home screen (call) |
| Hold the screen for 3 seconds | Settings (call) |

A detail screen closes after 30 seconds without a touch (call).

Settings has three actions: change the brightness, start the setup again, and show the device information (call).

## First start

1. The device opens a temporary Wi-Fi network with a random password and shows a QR code for it.
2. The owner scans the code with a phone. A setup page opens.
3. The owner selects the home Wi-Fi and enters its password.
4. The device connects to the home Wi-Fi. The setup page stays available.
5. The owner searches for the city and selects it from the results.
6. The owner selects Celsius or Fahrenheit, and 12-hour or 24-hour time.
7. The device closes the temporary network and shows the home screen.

If the Wi-Fi password is wrong, the setup page says so and asks again. The device stores these values in its own flash memory. The source code contains no password and no location.

## Data

The forecast comes from Open-Meteo. It is free for personal use and needs no account. The city search uses the geocoding service of Open-Meteo. A test request for seven days returned about 5.5 KB.

The device asks for a new forecast every 15 minutes (call). After a failure, it waits 1, 2, 4, and 8 minutes, then returns to 15 minutes (call). It uses HTTPS and checks the server certificate.

The time comes from an internet time server. If a battery is connected, the clock chip keeps UTC while the USB power is off. Each forecast supplies the local time offset, which also handles daylight saving time.

### When something fails

| Condition | Behavior |
|-----------|----------|
| No connection, forecast in memory | The scene continues from the stored hourly forecast. After 2 hours without an update, a small label shows its age |
| Stored forecast has run out | The sky, the clock, and the moon continue. The temperature shows "--". A message says that there is no connection |
| No valid time | The device shows "Getting the time" and does not show an incorrect sky |
| Invalid or incomplete reply | The device ignores the reply and keeps the old forecast |

The last good forecast is also stored in flash, so a restart without internet still shows the weather (call). The device writes it at most once per hour to protect the flash memory.

## Power and night

The device normally runs from USB power. The battery is for moves between rooms. On battery power, a small battery icon shows and the animation runs at 15 frames per second (call).

From 22:00 to 07:00, the screen dims to about 10 percent (call). A touch restores normal brightness for 15 seconds. The board has no documented light sensor, so the clock controls the dimming.

The picture turns with the device in steps of 90 degrees, so the device can stand on any edge. The motion sensor measures the direction of gravity. The picture turns after the new position is steady for 0.6 seconds. If the device lies flat, the picture keeps its last direction.

The date stands above the time in the top right corner, for example "Sun 27 Dec". On battery power, the battery sign stands before the date.

AMOLED screens can keep a faint mark of a picture that never moves. The text therefore moves by one or two pixels every few minutes (call).

## Structure

The code has two parts. The first part is portable C++ without any ESP-IDF code, so it also runs on the Mac.

| Unit | Purpose | Portable |
|------|---------|----------|
| `astro` | Sun height, moon phase | Yes |
| `forecast` | Reads the reply, answers "what is the weather at time t" | Yes |
| `scene` | Draws the landscape for a time, a forecast, and a moon phase | Yes |
| `ui` | LVGL screens, text, and gestures | Yes |
| `net` | Wi-Fi, setup page, forecast requests, internet time | No |
| `device` | Screen, touch, clock chip, power chip, brightness, storage | No |
| `simulator` | Runs `scene` and `ui` in a window on the Mac | Mac only |

`scene` receives plain values and never reads the clock or the network. Any moment of any day can therefore be drawn and tested.

One processor core draws. The other core handles the network.

The device part uses the published board package `waveshare/esp32_s3_touch_amoled_2_16`, version 2.0.2 or newer, with ESP-IDF 5.5.5 or newer. The typeface is Urbanist, which has an open license.

## Main risk: animation speed

A browser on a Mac does not show how fast the board is. The first test on the board therefore draws the heaviest scene, which is a storm, and measures the frame rate. This happens before the final artwork.

If the result is below 20 frames per second, reduce the work in this order:

1. Store the sky and the far hills as a picture, and redraw them once per minute.
2. Store the clouds as pictures, without live shadows.
3. Redraw only the parts of the screen that changed.
4. Use fewer raindrops and snowflakes.

## Tests

- Automatic tests on the Mac compare the moon phase and the sun position with published values.
- Automatic tests give good and damaged replies to the forecast reader.
- Automatic tests draw the hill with flat and extreme temperatures.
- The simulator saves pictures of fixed moments for each scene. A test compares them with approved pictures.
- On the board, a person checks setup, loss of Wi-Fi, a restart without internet, touch, night dimming, and 24 hours of continuous operation.

## Done means

- The home screen on the board matches the mockup in layout, colors, and mood.
- The owner reads the current temperature and the next hours from the normal desk position.
- The heaviest scene reaches at least 20 frames per second.
- The device runs for 24 hours without a restart and recovers alone after a loss of Wi-Fi.

## Left to the builder

- File layout, drawing methods, picture formats, and memory layout.
- Exact animation timing within the mood of the mockup.
- Layout details of the three detail screens. The owner sees them in the simulator before they are final.
- The method for creating the house pictures from the mockup.
