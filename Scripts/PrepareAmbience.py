"""Prepare the recorded ambience loops for Unreal import (requires ffmpeg and NumPy)."""

import hashlib
from pathlib import Path
import subprocess
from urllib.parse import quote
from urllib.request import Request, urlopen
import wave

import numpy as np


MEDIA = Path(__file__).resolve().parents[1] / "Saved" / "PillowMedia"
RATE = 44_100
SOURCES = (
    ("S_Ocean", "Oceanwavescrushing.ogg", 6, 52, 4_500, 0.046),
    ("S_Brook", "Brook_sound.ogg", 1, 14, 5_000, 0.039),
    ("S_Crickets", "Ringing_cricket_winding_down.ogg", 5, 35, 5_200, 0.022),
)


def fetch(filename):
    path = MEDIA / filename
    if not path.exists():
        key = hashlib.md5(filename.encode()).hexdigest()
        url = f"https://upload.wikimedia.org/wikipedia/commons/{key[0]}/{key[:2]}/{quote(filename)}"
        req = Request(url, headers={"User-Agent": "PillowStars/0.1 (Wikimedia Commons ambient audio downloader)"})
        with urlopen(req, timeout=45) as response:
            path.write_bytes(response.read())
    return path


def prepare(name, filename, offset, length, lowpass, rms):
    raw = subprocess.check_output([
        "ffmpeg", "-v", "error", "-ss", str(offset), "-i", str(fetch(filename)), "-t", str(length),
        "-af", f"highpass=f=60,lowpass=f={lowpass}", "-ac", "2", "-ar", str(RATE), "-f", "f32le", "-",
    ])
    samples = np.frombuffer(raw, dtype="<f4").reshape(-1, 2)
    fade_length = int(1.5 * RATE)
    if len(samples) < fade_length * 4:
        raise ValueError(f"Recording is too short: {filename}")
    fade = np.linspace(0, 1, fade_length, dtype=np.float32)[:, None]
    fade = fade * fade * (3 - 2 * fade)
    seam = samples[-fade_length:] * (1 - fade) + samples[:fade_length] * fade
    loop = np.concatenate((samples[fade_length:-fade_length], seam))
    loop *= min(rms / float(np.sqrt(np.mean(loop ** 2))), 0.24 / float(np.max(np.abs(loop))))
    assert np.max(np.abs(loop[0] - loop[-1])) < 0.03
    with wave.open(str(MEDIA / f"{name}.wav"), "wb") as output:
        output.setnchannels(2)
        output.setsampwidth(2)
        output.setframerate(RATE)
        output.writeframes((loop * 32767).astype("<i2").tobytes())
    print(f"{name}: {len(loop) / RATE:.1f}s, peak {np.max(np.abs(loop)):.3f}")


if __name__ == "__main__":
    MEDIA.mkdir(parents=True, exist_ok=True)
    for source in SOURCES:
        prepare(*source)
