# Buttons and nature sounds design

Date: 2026-12-27
Status: approved on 2026-12-27
Extends: `2026-12-23-weather-station-design.md`. This design removes "Sound" from the non-goals of that document.

Items marked "(call)" are the designer's decisions, not statements from the owner. The owner can change any of them.

## Intent

The board has three physical buttons and a speaker, and the software uses none of them. The owner wants the station to play nature sounds that match the weather, and wants a button that turns the display off. The third button plays the next 24 hours, which answers "what comes during the day" in a few seconds.

## Buttons

| Button | Connection | Short press | Hold |
|--------|------------|-------------|------|
| Power | Power chip AXP2101 | Display off or on | Not used. The power chip can cut the power (to be measured) |
| Custom | GPIO18 | Sound on or off | Change the volume |
| Boot | GPIO0 | Play the next 24 hours | Not used |

- A short press acts when the button is released (call).
- If the display is off, a touch or a press of Power or Boot only turns it on (call). The Custom button still changes the sound, and the display stays off.
- During the first setup, only the Power button works (call).

## Display off

- The screen goes black and drawing stops. The forecast, the clock, and the sound continue.
- After a power loss, the display starts in the on state (call).
- The night dimming does not change. A button press counts as a touch, so it gives normal brightness for 15 seconds.

## Sound

| Weather | Day | Night |
|---------|-----|-------|
| Clear, partly cloudy | Birds | Crickets |
| Overcast, fog | Fireplace and a purring cat | The same |
| Rain | Rain | Rain |
| Storm | Rain with thunder | Rain with thunder |
| Snow | Fireplace | Fireplace |

- Sound is off until the owner turns it on. The station stores the on or off state and the volume (call).
- When the weather or the time of day changes, one sound fades into the next in about 3 seconds (call).
- Sound stops by itself at 22:00. If it was on, it returns at 07:00 (call).
- If the owner presses the button between 22:00 and 07:00, the sound plays for 30 minutes and then fades out (call).
- While the Custom button is held, the volume moves through five levels, one level each half second, and starts again at the lowest level (call).
- A small speaker icon with the volume level shows for 2 seconds after each change (call).
- Thunder in the sound does not follow the lightning on the screen (call).
- If there is no forecast or no valid time, no sound plays.

The first version had wind for gray days and snow. The owner heard it as noise, so home sounds replaced it.

## Show me the day

- One press plays the next 24 hours in about 15 seconds. The sun and moon move, the weather changes, and the clock, temperature, and hill follow the played time.
- At the end, the picture returns to now. A second press, a touch, or a swipe stops it at once.
- The press works from every screen except the setup, and first returns to the home screen (call).
- If sound is on, it continues with the sound of the present weather (call).
- If less than 24 hours of forecast are left, it plays what is left. Without a forecast, the press does nothing.

## Approaches

The sounds can come from three places.

1. **Short recordings inside the program (recommended).** Six loops of 24 to 40 seconds need about 1.9 MB, at 22,050 samples per second and 4 bits per sample. The program has about 6 MB free. They sound real and need no extra parts.
2. **Sounds that the program calculates.** Rain and wind work well, but birds and crickets sound artificial.
3. **Files on a memory card.** The owner can change them freely, but the owner must buy and prepare a card.

The repository is public, so every recording must be in the public domain (CC0). The repository lists the source of each one.

## Structure

| Unit | Purpose | Portable |
|------|---------|----------|
| `buttons` | Turns raw up and down signals into short presses and holds | Yes |
| `soundscape` | Chooses the sound and its loudness from the weather, time, and settings | Yes |
| `mixer` | Decodes, loops, and fades the recordings | Yes |
| `day_player` | Turns the seconds since the press into the time to show | Yes |
| `device/keys` | Reads GPIO18, GPIO0, and the power chip | No |
| `device/speaker` | Sends samples to the sound chip ES8311 | No |

`Ui::update` already receives the time to show, so the 24 hour playback passes a different time and needs no second drawing path.

Stored settings from the present version must stay readable, so an update does not need a new setup.

## Risks

- **Playback speed.** The still parts of the scene are kept in one picture, which is drawn again when the light changes. During playback the light changes all the time. The first task measures this. If it is slower than 20 frames per second, that picture is renewed less often during playback.
- **Sound and drawing together.** Sound needs memory and processor time. The minimum of 20 frames per second in the heaviest scene still applies.
- **Speaker quality.** A small speaker plays low sounds badly. The owner listens to all sounds on the real device before they are final.

## Tests

- On the Mac: button timing, sound choice for each weather and hour, fades, loop joints, the 22:00 rule, playback time, and reading of old stored settings.
- In the simulator: three keys act as the buttons, and the Mac plays the sound.
- On the board: all three buttons, a long hold of the Power button, frame rate with sound in a storm, and frame rate during playback.

## Done means

- Each button does what the table says on the real device.
- The owner approves each sound and the playback.
- With sound on, the animation still runs at 20 frames per second or faster.
