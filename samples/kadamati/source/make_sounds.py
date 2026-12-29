"""The engine, the ground under the wheels and small signals. Needs numpy and ffmpeg.

    python3 make_sounds.py <folder of the project Sega-Rally-Demo>

From that project: the four backfires (pop_0 to pop_3) and the noise under all rolling sounds (noise_loop).
Sounds and music from OpenGameArt.org are listed in CREDITS.md; they are not made here.
"""
import math
import os
import subprocess
import sys
import wave

import numpy as np

RATE = 44100
OUT = "../sounds/"
rng = np.random.default_rng(3)


def theirs(name):
    with wave.open(sys.argv[1].rstrip("/") + f"/assets/audio/{name}.wav") as f:
        return np.frombuffer(f.readframes(f.getnframes()), "<i2").astype(float) / 32768


def save(name, x, peak=0.8, quality=4):
    x = np.asarray(x, dtype=float)
    x = x / (np.abs(x).max() + 1e-9) * peak
    path = OUT + name
    with wave.open(path + ".wav", "wb") as f:
        f.setnchannels(1), f.setsampwidth(2), f.setframerate(RATE)
        f.writeframes((x * 32767).astype("<i2").tobytes())
    if quality is None:                                   # loops stay WAV: they must not get a gap
        return
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", path + ".wav", "-c:a", "libvorbis", "-q:a", str(quality), path + ".ogg"], check=True)
    os.remove(path + ".wav")


def shape(x, curve):
    """Filter for a loop: `curve` gives the strength for each frequency. The end still fits to the beginning."""
    f = np.fft.rfftfreq(len(x), 1 / RATE)
    return np.fft.irfft(np.fft.rfft(x) * curve(f), len(x))


def hill(f, centre, width):
    return np.exp(-(np.log(np.maximum(f, 1) / centre) / width) ** 2)


ENGINE = {"engine_low": 0.22, "engine_middle": 0.52, "engine_high": 0.88}      # the revs at which each loop was "recorded"


def engine():
    """Four cylinders that do not fire quite equally, through the hollow sound of a short exhaust. scripts/sound.lua
    changes the pitch of the loops with the revs and mixes them."""
    for name, revs in ENGINE.items():
        turns = 17 + 92 * revs                             # crankshaft turns per second
        cycle = 2 / turns                                  # two turns until all four have fired
        cycles = max(8, int(1.6 / cycle))
        n = int(round(cycles * cycle * RATE))
        t = np.arange(n) / n * cycles * 4                  # counts the fires
        r = np.random.default_rng(100)
        strength = np.array([1.0, 0.86, 0.95, 0.80])
        number = np.floor(t).astype(int)
        each = strength[number % 4] * (1 + 0.09 * r.standard_normal(cycles * 4)[number])
        phase = t - number
        pulse = each * (np.exp(-phase * 5.5) * np.sin(2 * math.pi * phase * 1.0) + 0.45 * np.exp(-phase * 9) * np.sin(2 * math.pi * phase * 2.6))
        rough = np.resize(theirs("noise_loop"), n) * np.exp(-phase * 3) * each * (0.10 + 0.16 * revs)
        x = pulse + rough
        x = np.tanh(x * (1.6 + 1.7 * revs))                # harder when it works harder
        fire = turns * 2
        x = shape(x, lambda f: (0.25 + 1.5 * hill(f, 115, 0.55) + 1.1 * hill(f, 330, 0.45) + (0.5 + 0.7 * revs) * hill(f, 900, 0.5) + 0.35 * revs * hill(f, 2300, 0.45))
                  * (f > 30) * np.minimum(1, (np.maximum(f, 1) / fire) ** 0.5) / (1 + (f / (1700 + 3200 * revs)) ** 2))
        whistle = 0.02 * revs ** 3 * np.sin(2 * math.pi * np.arange(n) / n * round(cycles * cycle * (1800 + 2600 * revs)))   # turbo
        x = x / x.std() * 0.16 + whistle
        save(name, x, 0.72, None)


def ground():
    base = theirs("noise_loop")
    base = base - base.mean()
    n = len(base)

    def grains(count, low, high, seed):
        """Single small stones."""
        r, x = np.random.default_rng(seed), np.zeros(n)
        for _ in range(count):
            length = int(r.uniform(0.002, 0.012) * RATE)
            f = r.uniform(low, high)
            tt = np.arange(length) / RATE
            one = np.sin(2 * math.pi * f * tt + r.uniform(0, 6)) * np.exp(-tt * r.uniform(250, 900)) * r.random() ** 2
            i = r.integers(n)
            x[np.arange(i, i + length) % n] += one
        return x
    slow = shape(base, lambda f: (f < 9).astype(float))
    slow = 1 + 0.35 * slow / np.abs(slow).max()
    norm = lambda x: x / x.std()
    save("gravel", (norm(shape(base, lambda f: hill(f, 520, 0.8) + 0.5 * hill(f, 2600, 0.6))) + 1.3 * norm(grains(900, 900, 5200, 1))) * slow, 0.8, None)
    save("mud", (norm(shape(base, lambda f: hill(f, 190, 0.7) + 0.35 * hill(f, 900, 0.5))) + 0.8 * norm(grains(260, 160, 700, 2))) * slow, 0.8, None)
    save("grass", norm(shape(base, lambda f: 0.5 * hill(f, 260, 0.6) + hill(f, 3400, 0.7))) * slow, 0.6, None)
    save("water", (norm(shape(base, lambda f: hill(f, 900, 1.0) + 0.7 * hill(f, 4200, 0.7))) + 0.9 * norm(grains(500, 400, 2200, 3))) * slow, 0.8, None)
    save("slide", (norm(shape(base, lambda f: hill(f, 1100, 0.45) + 0.3 * hill(f, 300, 0.4))) + 1.0 * norm(grains(1700, 1400, 6500, 4))) * slow, 0.75, None)
    save("wind", norm(shape(base, lambda f: hill(f, 330, 0.8) + 0.15 * hill(f, 1800, 0.6))) * slow, 0.6, None)


def tone(parts, length, attack=0.004):
    """parts: (start, frequency, seconds until it is quiet, strength)"""
    t = np.arange(int(length * RATE)) / RATE
    x = np.zeros(len(t))
    for start, f, fall, strength in parts:
        q = np.maximum(t - start, 0)
        on = np.clip(q / attack, 0, 1)
        x += strength * on * np.exp(-q * 5 / fall) * (np.sin(2 * math.pi * f * q) + 0.3 * np.sin(4 * math.pi * f * q) * np.exp(-q * 9 / fall) + 0.12 * np.sin(6 * math.pi * f * q) * np.exp(-q * 14 / fall))
    return x * np.clip((length - t) / 0.02, 0, 1)


def signals():
    save("count", tone([(0, 523, 0.4, 1)], 0.45))
    save("check", tone([(0, 659, 0.35, 1), (0.09, 988, 0.6, 1)], 0.75))
    save("call", tone([(0, 740, 0.12, 1), (0.07, 740, 0.12, 0.6)], 0.25))
    save("finish", tone([(0, 523, 0.6, 1), (0.13, 659, 0.6, 1), (0.26, 784, 0.7, 1), (0.42, 1047, 1.3, 1), (0.42, 784, 1.3, 0.5)], 1.8))
    save("reset", tone([(0, 392, 0.2, 1), (0.08, 294, 0.35, 1)], 0.5))
    save("menu_move", tone([(0, 880, 0.07, 1)], 0.09), 0.5)
    save("menu_choose", tone([(0, 660, 0.12, 1), (0.05, 990, 0.2, 1)], 0.3), 0.6)
    t = np.arange(int(0.10 * RATE)) / RATE
    save("shift", rng.standard_normal(len(t)) * np.exp(-t * 90) * 0.4 + np.sin(2 * math.pi * 160 * t) * np.exp(-t * 60), 0.7)
    # The car comes down: a dull blow and the springs
    t = np.arange(int(0.55 * RATE)) / RATE
    low = np.sin(2 * math.pi * (46 * t + 22 * (1 - np.exp(-t * 18)) / 18 * 3)) * np.exp(-t * 9)
    dirt = np.convolve(rng.standard_normal(len(t)), np.ones(14) / 14, "same") * np.exp(-t * 13)
    save("land", low + dirt * 1.1, 0.9)
    for k in range(4):
        x = theirs(f"pop_{k}")
        save(f"pop_{k + 1}", x, 0.8)


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    engine()
    ground()
    signals()
