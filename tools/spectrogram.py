#!/usr/bin/env python3
# LLM maintained
"""Makes one picture with the spectrograms of several WAV files, and prints how loud each octave is.

    python3 -m venv venv && venv/bin/pip install numpy pillow
    venv/bin/python tools/spectrogram.py out.png a.wav b.wav ...

Time goes to the right, pitch goes up. The left number is the highest pitch of the picture in kHz. tools/sounddump.c
creates the files. A recording to compare with must be converted to WAV first, for instance with afconvert on macOS:
afconvert -f WAVE -d LEI16 in.mp3 out.wav

Options, before the names of the files: max=[kHz] (default: 12), log=1 (each octave has the same height, from 50 Hz),
start=[s] and seconds=[s] (only this part of each file), columns=[number], range=[dB] (default: 70),
page=1 (for the web page: dark on paper, without text)
"""
import os
import sys
import wave

import numpy as np
from PIL import Image, ImageDraw

WIDTH, HEIGHT = 900, 260
SIZE = 1024     # samples of a spectrum
PAPER, INK = (241, 232, 207), (58, 48, 40)


def read_wav(path, start, seconds):
    with wave.open(path) as f:
        rate, channels = f.getframerate(), f.getnchannels()
        assert f.getsampwidth() == 2, f"{path}: only 16 bit"
        f.setpos(min(int(start * rate), f.getnframes()))
        num = int(seconds * rate) if seconds > 0 else f.getnframes()
        data = np.frombuffer(f.readframes(num), dtype="<i2").astype(np.float32) / 32768.0
    return rate, data.reshape(-1, channels).mean(axis=1)


# power in dB, one row for each moment
def spectrum(rate, data):
    step = max(1, (len(data) - SIZE) // (2 * WIDTH))
    first = np.arange(0, max(1, len(data) - SIZE), step)
    window = np.hanning(SIZE)
    frames = np.stack([data[i:i + SIZE] for i in first]) * window
    power = np.abs(np.fft.rfft(frames, axis=1)) ** 2 / np.sum(window ** 2) / SIZE * 2
    return 10 * np.log10(power + 1e-14)


def picture(rate, db, args):
    top = min(float(args.get("max", 12)) * 1000, rate / 2)
    t = np.linspace(1, 0, HEIGHT)
    freq = 50 * (top / 50) ** t if "log" in args else top * t
    rows = np.clip((freq / rate * SIZE).round().astype(int), 0, SIZE // 2)
    image = Image.fromarray(db[:, rows].T.astype(np.float32)).resize((WIDTH, HEIGHT), Image.BILINEAR)
    db = np.asarray(image)
    high = np.percentile(db, 99.8)
    v = np.clip(1 + (db - high) / float(args.get("range", 70)), 0, 1)
    if "page" in args:
        ink = (v ** 1.5)[..., None]
        return Image.fromarray((np.array(PAPER) * (1 - ink) + np.array(INK) * ink).astype(np.uint8)), top
    rgb = np.stack([np.clip(1.6 * v - 0.3, 0, 1), np.clip(2.2 * v - 1.1, 0, 1), np.clip(1.5 * v, 0, 0.6)], axis=-1)
    return Image.fromarray((rgb * 255).astype(np.uint8)), top


def print_octaves(name, rate, data):
    power = np.zeros(SIZE // 2 + 1)
    window = np.hanning(SIZE)
    for i in range(0, max(1, len(data) - SIZE), SIZE):
        power += np.abs(np.fft.rfft(data[i:i + SIZE] * window)) ** 2
    freq = np.arange(len(power)) * rate / SIZE
    total = power[1:].sum() + 1e-12
    bands = []
    for low in (62, 125, 250, 500, 1000, 2000, 4000, 8000):
        share = power[(freq >= low) & (freq < 2 * low)].sum() / total
        bands.append(f"{low}: {10 * np.log10(share + 1e-9):.0f}")
    level = 10 * np.log10(np.mean(data ** 2) + 1e-12)
    center = (power * freq).sum() / power.sum()
    print(f"{name:24} {level:6.1f} dB, center {center:5.0f} Hz, octaves in dB  {'  '.join(bands)}")


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    args = dict(a.split("=", 1) for a in sys.argv[2:] if "=" in a)
    paths = [a for a in sys.argv[2:] if "=" not in a]
    columns = int(args.get("columns", 2))
    lines = (len(paths) + columns - 1) // columns
    sheet = Image.new("RGB", (columns * (WIDTH + 10), lines * (HEIGHT + 24)), "white")
    draw = ImageDraw.Draw(sheet)
    for i, path in enumerate(paths):
        rate, data = read_wav(path, float(args.get("start", 0)), float(args.get("seconds", 0)))
        name = os.path.splitext(os.path.basename(path))[0]
        if len(data) <= SIZE:
            print(f"{name}: too short")
            continue
        image, top = picture(rate, spectrum(rate, data), args)
        x, y = i % columns * (WIDTH + 10), i // columns * (HEIGHT + 24)
        sheet.paste(image, (x, y if "page" in args else y + 20))
        if "page" not in args:
            draw.text((x + 4, y + 4), f"{top / 1000:.0f} kHz   {name}   {len(data) / rate:.1f} s", fill="black")
        print_octaves(name, rate, data)
    if "page" in args:
        # without the margins on the right and below
        width = 1280
        sheet = sheet.crop((0, 0, sheet.width - 10, sheet.height - 24))
        sheet = sheet.resize((width, width * 340 // 1280), Image.LANCZOS)
    sheet.save(sys.argv[1])


if __name__ == "__main__":
    main()
