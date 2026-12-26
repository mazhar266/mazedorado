"""Makes the sounds that were not recorded: chimes, tower bells, gusts and the breath. Needs numpy and ffmpeg."""
import os
import subprocess

import numpy as np

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "sounds")
RATE = 44100
rng = np.random.default_rng(12)


def save(name, a, peak=0.8, fade=0.03, folder="sounds", quality="4"):
    a = np.asarray(a, float)
    n = int(fade * RATE)
    if n:
        a[-n:] *= np.linspace(1, 0, n)
    a = (a / np.abs(a).max() * peak * 32767).astype("<i2")
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "s16le", "-ar", str(RATE), "-ac", "1", "-i", "-", "-map_metadata", "-1",
                    "-fflags", "+bitexact", "-flags:a", "+bitexact", "-c:a", "libvorbis", "-q:a", quality, os.path.join(OUT, "..", folder, name + ".ogg")],
                   input=a.tobytes(), check=True)


def time(seconds):
    return np.arange(int(seconds * RATE)) / RATE


def chime(notes, seconds, partials=((1, 1.0, 3.0), (2.0, 0.35, 4.5), (3.01, 0.18, 7), (5.4, 0.07, 12)), gap=0.0):
    """Notes in hertz, one after the other; each partial has a ratio, a loudness and how fast it fades."""
    t = time(seconds)
    out = np.zeros_like(t)
    for i, f in enumerate(notes):
        s = int(i * gap * RATE)
        u = t[: len(t) - s]
        for ratio, loud, fade in partials:
            out[s:] += loud * np.sin(2 * np.pi * f * ratio * u) * np.exp(-u * fade) * np.minimum(1, u * 400)
    return out


def noise_band(seconds, low, high):
    """Noise between two frequencies, which can change over time."""
    n = int(seconds * RATE)
    spectrum = np.fft.rfft(rng.normal(size=n))
    f = np.fft.rfftfreq(n, 1 / RATE)
    spectrum *= np.exp(-((np.log(np.maximum(f, 1)) - np.log((low * high) ** 0.5)) / (0.5 * np.log(high / low))) ** 2)
    a = np.fft.irfft(spectrum, n)
    return a / np.abs(a).max()


def bump(t, start, top, end):
    return np.clip((t - start) / (top - start), 0, 1) ** 2 * np.clip((end - t) / (end - top), 0, 1) ** 1.5


C4, D4, E4, G4, A4 = 261.63, 293.66, 329.63, 392.0, 440.0

if __name__ == "__main__":
    save("chime_small", chime([E4 * 2, A4 * 2], 1.1, gap=0.09))
    save("chime_stage", chime([C4, G4, C4 * 2, E4 * 2, G4 * 2, C4 * 4], 3.6, ((1, 1.0, 1.4), (2.0, 0.4, 2.2), (3.01, 0.2, 4), (5.4, 0.08, 8)), 0.13))
    bell = ((0.5, 0.5, 0.45), (1, 1.0, 0.7), (1.19, 0.5, 1.0), (1.5, 0.35, 1.3), (2.0, 0.5, 1.6), (2.74, 0.25, 2.8), (3.76, 0.15, 4.5))
    save("tower_bell", chime([196.0], 6.0, bell), fade=0.8)
    save("tower_bell_high", chime([293.66], 5.0, bell), fade=0.8)
    t = time(0.55)
    save("breath", (noise_band(0.55, 300, 1500) + 0.35 * noise_band(0.55, 1500, 5000)) * bump(t, 0, 0.10, 0.55) + 0.25 * np.sin(2 * np.pi * (90 - 40 * t) * t) * bump(t, 0, 0.05, 0.4))
    t = time(2.4)
    save("gust", (noise_band(2.4, 180, 700) + 0.4 * noise_band(2.4, 600, 1800) * (0.6 + 0.4 * np.sin(5 * t))) * bump(t, 0, 0.9, 2.4))
    t = time(0.9)
    save("ignite", (noise_band(0.9, 120, 900) + 0.3 * noise_band(0.9, 1200, 5000)) * bump(t, 0, 0.06, 0.9))
    t = time(0.42)
    f = 330 + 260 * np.minimum(t / 0.12, 1)
    save("alert", np.sin(2 * np.pi * np.cumsum(f) / RATE) * (1 + 0.5 * np.sign(np.sin(2 * np.pi * 34 * t))) * bump(t, 0, 0.03, 0.42), 0.5)
    t = time(0.7)
    f = 392 + 196 * (t > 0.16) + 196 * (t > 0.32)
    save("purr", np.sin(2 * np.pi * np.cumsum(f) / RATE) * (1 + 0.6 * np.sin(2 * np.pi * 27 * t)) * bump(t, 0, 0.05, 0.7), 0.5)
    t = time(1.6)
    f = 440 * 2 ** (-t * 1.2)
    save("cold", (np.sin(2 * np.pi * np.cumsum(f) / RATE) + 0.4 * np.sin(4 * np.pi * np.cumsum(f) / RATE)) * bump(t, 0, 0.05, 1.6), 0.5)
    t = time(2.0)
    hum = sum(np.sin(2 * np.pi * h * 220 * t) / (i + 1) for i, h in enumerate((1, 1.5, 2, 3)))
    save("beam", hum * (0.8 + 0.2 * np.sin(2 * np.pi * 2 * t)), 0.4, 0.002)
    # Wind without end: noise from a Fourier sum fits to itself, and so do swells with whole periods.
    t = time(36.0)
    swell = lambda *parts: sum(a * np.sin(2 * np.pi * (n * t / 36.0 + p)) for n, a, p in parts)
    low = noise_band(36.0, 110, 420) * (0.65 + 0.35 * swell((3, 0.6, 0.1), (7, 0.4, 0.6)))
    high = noise_band(36.0, 500, 1100) * np.clip(0.35 + 0.65 * swell((4, 0.6, 0.35), (9, 0.4, 0.8)), 0, None)
    save("wind", low + 0.30 * high, 0.45, 0, "music", "3")
