#!/usr/bin/env python3
"""Turns recordings into the sound loops in core/assets/sounds. Needs ffmpeg.

Usage: tools/make_sounds.py FOLDER_WITH_RECORDINGS [FOLDER_FOR_WAV_FILES]
SOURCES.md in core/assets/sounds names the recordings and where they come from. The second folder
receives normal WAV files of the loops, for listening.
"""
import array
import math
import pathlib
import subprocess
import sys
import wave

RATE = 22050
FADE = 2 * RATE  # the end of a loop fades into its beginning
PEAK = 30000
OUT = pathlib.Path(__file__).resolve().parent.parent / "core/assets/sounds"

# The small speaker cannot play tones below about 200 Hz. They would only use up loudness.
PLAIN = "highpass=f=200,highpass=f=200"
# Keeps the chirps at 3.6 kHz and removes the buzz of many insects above them. gate() does the rest.
CHIRPS = ",".join(["highpass=f=3350"] * 4 + ["lowpass=f=3850"] * 4)
# Keeps the crackling and removes the rumble and hiss of the recording.
FIRE = "highpass=f=500,highpass=f=500,afftdn=nr=15:nf=-40"
PURR = "highpass=f=120"  # a cat is low, and without this tone it is not a cat

# Length and mean loudness of each loop, and its layers: file, start in the file, start in the loop,
# length, loudness in dB, filter. A layer that is longer than its file repeats the file.
LOOPS = {
    "birds": (28, 3300, [("birds-isaiah658_0.ogg", 0, 0, 30, 0, PLAIN)]),
    "crickets": (24, 3300, [("09_Night_River_Crickets_Frogs.mp3", 64, 0, 26, 0, CHIRPS)]),
    "cozy": (27, 2000, [("fire.wav", 0, 0, 29, 0, FIRE),
                       ("cat_purrsleepy_loop.wav", 0, 4, 16.5, -3, PURR)]),
    "fireplace": (27, 3300, [("fire.wav", 0, 0, 29, 0, FIRE)]),
    "rain": (24, 3300, [("3.ogg", 5, 0, 26, 0, PLAIN)]),
    "thunder": (40, 3300, [("3.ogg", 1, 0, 42, 0, PLAIN), ("rain-thunder_0.ogg", 21.5, 9, 20, 3, PLAIN)]),
}

STEPS = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88,
         97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658,
         724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660,
         4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818,
         18500, 20350, 22385, 24623, 27086, 29794, 32767]
MOVES = [-1, -1, -1, -1, 2, 4, 6, 8]


def read(path, start, length, sound_filter):
    raw = subprocess.run(
        ["ffmpeg", "-v", "error", "-stream_loop", "-1", "-ss", str(start), "-t", str(length), "-i", str(path), "-ac", "1", "-ar", str(RATE),
         "-af", sound_filter, "-f", "f32le", "-"], check=True, capture_output=True).stdout
    return array.array("f", raw)


def mean_level(samples):
    return math.sqrt(sum(v * v for v in samples) / len(samples))


def gate(samples):
    """Keeps what is clearly louder than the background, and almost silences the background."""
    window, floor = RATE // 100, 0.04
    levels = [mean_level(samples[i : i + window]) for i in range(0, len(samples) - window, window)]
    quiet = sorted(levels)[len(levels) // 3]
    target = [min(1.0, max(floor, (v / quiet - 1.6) / 1.2)) for v in levels]
    # Opens one step early, so that a chirp keeps its beginning.
    target = [max(target[max(i - 1, 0) : i + 2]) for i in range(len(target))]
    gain = floor
    for i in range(len(samples)):
        gain += (target[min(i // window, len(target) - 1)] - gain) * 0.01
        samples[i] *= gain


def make_loop(folder, seconds, level, layers):
    total = [0.0] * (seconds * RATE + FADE)
    for file, start, at, length, db, sound_filter in layers:
        part = read(folder / file, start, length, sound_filter)
        if sound_filter == CHIRPS:
            gate(part)
        gain = 10 ** (db / 20) / mean_level(part)
        soft = min(RATE // 4, len(part) // 14) if at else 0  # a layer inside the loop starts and ends softly
        first = round(at * RATE)
        for i, v in enumerate(part[: len(total) - first]):
            edge = min(1.0, (i + 1) / soft, (len(part) - i) / (6 * soft)) if soft else 1.0
            total[first + i] += v * gain * edge
    size = seconds * RATE
    loop = total[:size]
    for i in range(FADE):  # equal power, because the two parts are not related
        x = i / FADE * math.pi / 2
        loop[i] = loop[i] * math.sin(x) + total[size + i] * math.cos(x)
    gain = level / mean_level(loop)
    # Loud moments bend softly instead of making everything else quiet.
    return [round(PEAK * math.tanh(v * gain / PEAK)) for v in loop]


def encode(samples):
    """IMA ADPCM. The second pass starts with the state at the end, so the joint has no step."""
    value = index = 0
    for _ in range(2):
        out = bytearray([value & 255, value >> 8 & 255, index, 0])
        low = 0
        for i, sample in enumerate(samples):
            step = STEPS[index]
            d = sample - value
            sign = 8 if d < 0 else 0
            d = abs(d)
            code, change = 0, step >> 3
            for bit, part in ((4, step), (2, step >> 1), (1, step >> 2)):
                if d >= part:
                    code |= bit
                    d -= part
                    change += part
            value = max(-32768, min(32767, value - change if sign else value + change))
            index = max(0, min(88, index + MOVES[code]))
            if i % 2:
                out.append(low | (code | sign) << 4)
            else:
                low = code | sign
    return bytes(out)


def main():
    folder = pathlib.Path(sys.argv[1])
    for name, (seconds, level, layers) in LOOPS.items():
        loop = make_loop(folder, seconds, level, layers)
        data = encode(loop)
        (OUT / f"{name}.adpcm").write_bytes(data)
        print(f"{name}: {seconds} s, {len(data)} bytes, level {mean_level(loop):.0f}, peak {max(map(abs, loop))}")
        if len(sys.argv) > 2:
            with wave.open(str(pathlib.Path(sys.argv[2]) / f"{name}.wav"), "wb") as w:
                w.setnchannels(1), w.setsampwidth(2), w.setframerate(RATE)
                w.writeframes(array.array("h", loop).tobytes())


if __name__ == "__main__":
    main()
