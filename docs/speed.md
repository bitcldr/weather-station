# Animation speed on the board

Measured on 2026-12-24 with a speed test that commit `ac0c065` still has in `firmware/main/main.cpp`, 8 seconds per scene, at 240 MHz.
The network, the house, and the text were not part of this test.

| Scene | Day (fps) | Night (fps) |
|-------|-----------|-------------|
| Clear | 31.2 | 32.2 |
| Cloudy | 30.3 | 32.2 |
| Fog | 31.0 | 32.3 |
| Rain | 32.1 | 31.2 |
| Snow | 29.6 | 31.2 |
| Storm | 29.9 | 30.6 |

The first version reached 13.4 fps in the night storm. The minimum is 20 fps.

## What made the difference

| Change | Night storm (fps) |
|--------|-------------------|
| First version: full picture in external memory | 13.4 |
| Strips in internal memory | 13.5 |
| No square root or division per pixel, solid cloud parts filled at once | 18.1 |
| Drops, flakes, and stars drawn once and then stamped | 18.9 |
| Shared table fetched once per function | 29.8 |

The last cause was hidden. Each access to a C++ `static` local variable takes a lock on the ESP32.
A loop did this thousands of times per frame. Do not call such a function inside a loop.

The refresh now takes about 30 ms. Sending one frame to the panel at 40 MHz takes at least 23 ms of that.

## With the home screen on top

Measured on 2026-12-24 with the house, the text, and the weather icons, but without the network.

| Scene | Day (fps) | Night (fps) |
|-------|-----------|-------------|
| Clear | 26.8 | 28.2 |
| Cloudy | 26.0 | 27.4 |
| Fog | 26.0 | 26.7 |
| Rain | 26.7 | 25.2 |
| Snow | 24.7 | 25.9 |
| Storm | 24.2 | not measured |

## With a detail screen open

Measured on 2026-12-24 in the storm, by day. The first version put a dark layer over the whole
picture. That blends every pixel once more in each frame, and "sun and moon" reached only 13.9 fps.
Now the scene uses dark colors itself.

| Screen | Speed (fps) |
|--------|-------------|
| Sun and moon | 26.3 |
| Hourly | 21.1 |
| Week | 21.4 |
| Settings | 24.8 |

## With the network

Measured on 2026-12-24 with the home screen and the temporary setup network open.

| Scene | Day (fps) | Night (fps) |
|-------|-----------|-------------|
| Clear | 26.4 | 27.8 |
| Cloudy | 25.7 | 27.4 |
| Fog | 23.6 | 26.7 |
| Rain | 26.8 | 24.9 |
| Snow | 24.3 | 25.9 |
| Storm | 23.7 | not measured |

The network does not slow the animation. The draw timer must not wait between frames: with a timer of 33 ms,
the speed fell to about 20 fps, because each frame takes 35 ms and then missed the next slot.
