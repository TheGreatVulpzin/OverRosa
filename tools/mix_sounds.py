"""Make a WAV file from the log of the sounds of the client, so a test or a video of a scene has its sound.

Usage:
    python -P tools/mix_sounds.py sounds.log out.wav [--fps 60] [--volume 1]

The client writes the log with SR_SOUND_LOG=<file> (src/client/audio/sound_log.c). The mix follows the rules of OpenAL: a sound of the game gets
quieter with the distance, a sound of a mod has its volume in the log, and the place of a sound says how loud it is in each ear. There is no Doppler
effect. The script needs numpy, and ffmpeg for the OGG files (on the PATH, or in SR_SMOKE_FFMPEG).
"""
import argparse
import math
import os
import subprocess
import wave

import numpy as np

RATE = 44100
STEP = 1024  # the samples between two changes of the volume


def read_sound(path):
    """The rate, and the samples with one column for each channel."""
    if path.lower().endswith(".ogg"):
        data = subprocess.run([os.environ.get("SR_SMOKE_FFMPEG", "ffmpeg"), "-v", "error", "-i", path, "-f", "f32le", "-ac", "2", "-ar", str(RATE), "-"],
                              capture_output=True, check=True).stdout
        return RATE, np.frombuffer(data, np.float32).reshape(-1, 2)
    with wave.open(path) as file:
        rate, width, count, channels = file.getframerate(), file.getsampwidth(), file.getnframes(), file.getnchannels()
        data = file.readframes(count)
    if width == 1:
        return rate, ((np.frombuffer(data, np.uint8).astype(np.float32) - 128) / 128).reshape(-1, channels)
    return rate, (np.frombuffer(data, "<i2").astype(np.float32) / 32768).reshape(-1, channels)


def read_log(path):
    """The listener of each frame, and the sounds with their changes."""
    listeners, playing, sounds = [], {}, []
    for line in open(path, encoding="utf-8", errors="replace"):
        kind, *rest = line.rstrip("\n").split(" ")
        if kind == "L":
            listeners.append([float(x) for x in rest[1:]])
        elif kind == "S":
            frame, source, loop, gain, pitch, reference, x, y, z = (float(v) for v in rest[:9])
            sound = {"start": int(frame), "end": None, "loop": loop > 0, "reference": reference, "path": " ".join(rest[9:]),
                     "changes": [(int(frame), gain, pitch)], "places": [(int(frame), (x, y, z))], "from": 0.0}
            if source in playing and playing[source]["end"] is None and playing[source]["loop"]:
                playing[source]["end"] = int(frame)
            playing[source] = sound
            sounds.append(sound)
        elif kind == "U" and float(rest[1]) in playing:
            playing[float(rest[1])]["changes"].append((int(rest[0]), float(rest[2]), float(rest[3])))
        elif kind == "P" and float(rest[1]) in playing:
            playing[float(rest[1])]["places"].append((int(rest[0]), tuple(float(v) for v in rest[2:5])))
        elif kind == "O" and float(rest[1]) in playing:
            playing[float(rest[1])]["from"] = float(rest[2])
        elif kind == "E" and float(rest[1]) in playing:
            playing[float(rest[1])]["end"] = int(rest[0])
    return listeners, sounds


def ears(sound, place, listener):
    """The volume of the left and of the right ear for a place."""
    gain, x, y, z, rx, ry, rz = listener
    if sound["reference"] == 0:
        return gain, gain
    dx, dy, dz = (a - b for a, b in zip(place, (x, y, z)))
    far = math.sqrt(dx * dx + dy * dy + dz * dz)
    if far > sound["reference"]:
        gain *= sound["reference"] / far
    side = (dx * rx + dy * ry + dz * rz) / far if far > 0.1 else 0.0
    turn = (side + 1) * math.pi / 4
    return gain * math.cos(turn) * math.sqrt(2), gain * math.sin(turn) * math.sqrt(2)


def add(mix, sound, listeners, fps):
    rate, data = read_sound(sound["path"])
    if sound["reference"] != 0 and data.shape[1] == 2:
        data = data.mean(axis=1, keepdims=True)  # a sound at a place has one channel
    at, changes, turn = sound["from"] * rate, sound["changes"], 0
    moves, move = sound["places"], 0
    first = int(sound["start"] * RATE / fps)
    last = len(mix) if sound["end"] is None else min(len(mix), int(sound["end"] * RATE / fps))
    before = None
    for start in range(first, last, STEP):
        frame = min(int(start * fps / RATE), len(listeners) - 1)
        while turn + 1 < len(changes) and changes[turn + 1][0] <= frame:
            turn += 1
        while move + 1 < len(moves) and moves[move + 1][0] <= frame:
            move += 1
        _, gain, pitch = changes[turn]
        count = min(STEP, last - start)
        places = at + np.arange(count) * rate / RATE * pitch
        at += count * rate / RATE * pitch
        if sound["loop"]:
            places %= len(data)
        elif places[0] >= len(data) - 1:
            break
        low, high = int(places.min()), int(places.max()) + 2  # a song is long, so look only at the part that plays
        now = [gain * ear for ear in ears(sound, moves[move][1], listeners[frame])]
        before = before or now
        for ear in (0, 1):
            near = data[low:high, ear % data.shape[1]]
            part = np.interp(places, np.arange(low, low + len(near)), near, right=0.0)
            mix[start:start + count, ear] += part * np.linspace(before[ear], now[ear], count)
        before = now


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("log")
    parser.add_argument("out")
    parser.add_argument("--fps", type=float, default=60, help="the frames in a second of the video")
    parser.add_argument("--volume", type=float, default=1)
    args = parser.parse_args()
    listeners, sounds = read_log(args.log)
    mix = np.zeros((int(len(listeners) * RATE / args.fps), 2), np.float32)
    missing = 0
    for sound in sounds:
        try:
            add(mix, sound, listeners, args.fps)
        except (OSError, wave.Error, subprocess.CalledProcessError):
            missing += 1
    mix = np.clip(mix * args.volume, -1, 1)
    with wave.open(args.out, "wb") as file:
        file.setnchannels(2)
        file.setsampwidth(2)
        file.setframerate(RATE)
        file.writeframes((mix * 32767).astype("<i2").tobytes())
    print(f"{len(sounds)} sounds, {missing} with no file, {len(listeners) / args.fps:.1f} s, highest value {np.abs(mix).max() if len(mix) else 0:.2f}")


if __name__ == "__main__":
    main()
