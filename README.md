# Weather station

A small animated weather display for the desk. It runs on the [Waveshare ESP32-S3-Touch-AMOLED-2.16](https://www.waveshare.com/esp32-s3-touch-amoled-2.16.htm), a board with a round-cornered touch screen of 480 x 480 pixels.

The home screen shows a landscape with a farmhouse. The sun and the moon move as in the real sky, and the moon has its real phase. The shape of the hill is the temperature of the next hours. The date and the time stand in the top right corner. Three buttons control the display, a quick view of the next 24 hours, and nature sounds.

![Six screens of the weather station: a clear morning, a cloudy noon, a rainy night, sun and moon, the next hours, and the next seven days](docs/images/screens.png)

The picture shows real screens of the program with sample weather. The case around them is a drawing.

## Use the device

| Gesture | Result |
|---------|--------|
| Tap the sky | Sun and moon |
| Tap the hill | The next 24 hours |
| Swipe up | The next seven days |
| Swipe down | Back to the home screen |
| Hold the screen for 3 seconds | Settings |

| Button | Result |
|--------|--------|
| Power | Display off or on |
| Boot | Plays the next 24 hours in 15 seconds. A touch or a second press stops it |
| Custom, the one that is not Power or Boot | Nature sounds on or off. Hold it to change the volume |

The sounds follow the weather: birds, crickets at night, rain, thunder, a fireplace when it snows, and a fireplace with a purring cat when the sky is gray. They stop at 22:00 and return at 07:00. If you press the button at night, the sound plays for 30 minutes.

If the display is off, a touch, Power, or Boot only turns it on. The sound button also works in the dark. Do not hold the Power button for 8 seconds, because the board then switches off.

The picture turns with the device, so the device can stand on any edge. From 22:00 to 07:00 the screen is dim. A touch makes it bright for 15 seconds.

## Set up the device

1. Connect the device to USB power. The first start shows a QR code.
2. Scan the code with a phone and join the network `Weather-XXXX`. If the phone says that this network has no internet, stay connected.
3. If the setup page does not open, go to `http://192.168.4.1`.
4. Select your Wi-Fi network and enter its password.
5. Search for your city and select it.
6. Select the units and tap Finish.

To change the network or the city, open Settings and tap "Set up again" two times. If no phone connects for 5 minutes, the device restarts with the old settings.

The device keeps the Wi-Fi password and the place in its own flash memory. The flash memory is not encrypted, so a person who holds the device can read them. The forecast service receives the coordinates of the place, rounded to about one kilometer.

## Get the code

You need Git 2.29 or newer, because this repository uses SHA-256 commit numbers.

```sh
git clone https://github.com/bitcldr/weather-station.git
cd weather-station
```

## Run it on a Mac

The simulator shows the same screens in a window, with a sample forecast. It needs CMake and SDL2.

```sh
brew install cmake sdl2
tools/test.sh
build/sim/sim
```

`tools/test.sh` builds the simulator and runs the automatic tests. The keys of the simulator are at the top of `sim/main.cpp`.

## Write it to the board

Install ESP-IDF v5.5.7 inside the project one time. Git ignores the `esp` folder.

```sh
git clone --depth 1 --branch v5.5.7 --recurse-submodules --shallow-submodules \
  https://github.com/espressif/esp-idf.git esp/esp-idf
IDF_TOOLS_PATH="$PWD/esp/tools" esp/esp-idf/install.sh esp32s3
```

Then connect the board and run this command. It replaces the program on the board.

```sh
tools/flash.sh
```

`tools/test_board.sh` runs the hardware tests. It removes the settings from the board, so the setup starts again after the next `tools/flash.sh`.

## Structure

| Folder | Contents |
|--------|----------|
| `core` | Sky, scene, forecast, and screens in portable C++ |
| `sim` | The simulator |
| `tests` | Automatic tests and approved pictures |
| `firmware/components/device` | Display, touch, buttons, speaker, storage, clock, power, and motion |
| `firmware/components/net` | Wi-Fi, setup page, internet time, and forecast requests |
| `docs` | Design, plan, and speed measurements |

## Credits

Weather data by [Open-Meteo.com](https://open-meteo.com/), under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The text uses the font Urbanist.

## License

The code is under the [MIT License](LICENSE). The font files in `core/assets` stay under the [SIL Open Font License](core/assets/urbanist-license.txt).

The nature sounds are public domain recordings (CC0). `core/assets/sounds/SOURCES.md` lists where they come from.
