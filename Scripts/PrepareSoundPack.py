"""Prepare the supplied sound pack for Unreal import using ffmpeg and NumPy."""

import argparse
from dataclasses import dataclass
from functools import lru_cache
from pathlib import Path
import subprocess
import wave
from zipfile import ZipFile

import numpy as np


OUTPUT = Path(__file__).resolve().parents[1] / "Saved" / "PillowSoundPack" / "Prepared"
RATE = 44_100
LOOP_FADE = 1.5


@dataclass(frozen=True)
class Excerpt:
    recording: str
    start: float
    highpass: int
    lowpass: int
    rms: float


# Short, filtered excerpts with room for quiet secondary layers.
LOOPS = (
    ("S_Rain", 22, (
        Excerpt("Rain_On_Window", 0.55, 105, 3700, 0.032),
        Excerpt("Rain_Ambience", 36, 70, 2650, 0.012),
    )),
    ("S_Ocean", 34, (
        Excerpt("Baltic_Sea_Waves", 20, 65, 3900, 0.038),
        Excerpt("Sea_Waves_Seagulls", 25, 100, 2800, 0.006),
    )),
    ("S_Brook", 30, (
        Excerpt("Creek_Flowing", 7, 90, 4200, 0.033),
    )),
    ("S_Crickets", 34, (
        Excerpt("Night_Crickets", 41, 120, 5000, 0.017),
        Excerpt("Frogs_Crickets_Night_Forest", 23, 115, 3900, 0.008),
    )),
    ("S_Campfire", 34, (
        Excerpt("Campfire_Forest", 47, 80, 4100, 0.029),
    )),
    ("S_ForestWind", 24, (
        Excerpt("Windy_Forest", 1.4, 110, 4300, 0.027),
    )),
)

SHOTS = (
    ("S_DoorOpen", 1.12, Excerpt("Door_Latch", 0.11, 100, 4100, 0.017)),
    ("S_DoorClose", 0.94, Excerpt("Door_Latch", 5.41, 110, 3900, 0.018)),
    ("S_FootstepWood1", 0.26, Excerpt("Footsteps_Wood", 0.047, 110, 3100, 0.020)),
    ("S_FootstepWood2", 0.25, Excerpt("Footsteps_Wood", 4.08, 115, 3000, 0.019)),
    ("S_FootstepWood3", 0.27, Excerpt("Footsteps_Wood", 10.25, 110, 3200, 0.021)),
    ("S_PetStroke", 0.68, Excerpt("Slow_Hair_Brush", 1.10, 130, 3000, 0.024)),
    ("S_ClothTouch", 0.32, Excerpt("Cloth_Rub", 4.40, 150, 4100, 0.017)),
    ("S_PageTurn", 0.66, Excerpt("Page_Turns", 11.23, 145, 4600, 0.015)),
)


class SoundPack:
    def __init__(self, archive):
        self.archive = archive

    @lru_cache(maxsize=3)
    def read(self, recording):
        suffix = "_" + recording + ".mp3"
        matches = [name for name in self.archive.namelist() if name.endswith(suffix)]
        if len(matches) != 1:
            raise ValueError(f"Expected one recording ending in {suffix}, found {len(matches)}")
        return self.archive.read(matches[0])

    def decode(self, excerpt, length, channels):
        raw = subprocess.run([
            "ffmpeg", "-nostdin", "-v", "error", "-i", "pipe:0",
            "-ss", str(excerpt.start), "-t", str(length),
            "-af", f"highpass=f={excerpt.highpass},lowpass=f={excerpt.lowpass}",
            "-ar", str(RATE), "-ac", str(channels), "-f", "f32le", "-",
        ], input=self.read(excerpt.recording), capture_output=True, check=True).stdout
        samples = np.frombuffer(raw, dtype="<f4").reshape(-1, channels)
        frames = round(length * RATE)
        if len(samples) < frames:
            raise ValueError(f"{excerpt.recording} is shorter than the requested excerpt")
        return samples[:frames].copy()


def ramp(seconds):
    x = np.linspace(0.0, 1.0, round(seconds * RATE), dtype=np.float32)[:, None]
    return x * x * (3.0 - 2.0 * x)


def taper(samples, fade_in, fade_out):
    attack = ramp(fade_in)
    release = ramp(fade_out)
    samples[:len(attack)] *= attack
    samples[-len(release):] *= release[::-1]
    return samples


def match_level(samples, target_rms, peak_ceiling):
    measured = float(np.sqrt(np.mean(samples ** 2)))
    if not np.isfinite(measured) or measured < 1e-6:
        raise ValueError("The selected excerpt is silent or invalid")
    samples *= target_rms / measured
    # Soften occasional hard clicks without pulling the whole ambience down.
    threshold = peak_ceiling * 0.65
    magnitude = np.abs(samples)
    bend = peak_ceiling - threshold
    over = np.maximum(magnitude - threshold, 0.0)
    return np.sign(samples) * (np.minimum(magnitude, threshold) + bend * np.tanh(over / bend))


def make_loop(pack, name, seconds, layers):
    loop = np.zeros((round(seconds * RATE), 2), dtype=np.float32)
    fade = ramp(LOOP_FADE)
    for excerpt in layers:
        samples = pack.decode(excerpt, seconds + LOOP_FADE, 2)
        seam = samples[-len(fade):] * (1.0 - fade) + samples[:len(fade)] * fade
        layer = np.concatenate((samples[len(fade):-len(fade)], seam))
        loop += match_level(layer, excerpt.rms, 0.19)

    if name == "S_ForestWind":
        leaves = Excerpt("Rustling_Leaves", 1.4, 140, 3600, 0.013)
        rustle = taper(match_level(pack.decode(leaves, 7, 2), leaves.rms, 0.12), 1.4, 2.1)
        first = round(7.3 * RATE)
        loop[first:first + len(rustle)] += rustle

    seam_delta = float(np.max(np.abs(loop[0] - loop[-1])))
    if seam_delta > 0.025:
        raise ValueError(f"{name} has a discontinuity across the loop: {seam_delta:.4f}")
    return loop


def write_wave(name, samples):
    peak = float(np.max(np.abs(samples)))
    rms = float(np.sqrt(np.mean(samples ** 2)))
    if not 0.0 < peak < 1.0:
        raise ValueError(f"{name} has an invalid output level: {peak}")
    path = OUTPUT / f"{name}.wav"
    with wave.open(str(path), "wb") as stream:
        stream.setnchannels(samples.shape[1])
        stream.setsampwidth(2)
        stream.setframerate(RATE)
        stream.writeframes(np.rint(samples * 32767).astype("<i2").tobytes())
    print(f"{name}: {len(samples) / RATE:.2f}s, {samples.shape[1]}ch, rms {rms:.3f}, peak {peak:.3f}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path, help="Path to the supplied ZIP of source recordings")
    args = parser.parse_args()
    OUTPUT.mkdir(parents=True, exist_ok=True)
    with ZipFile(args.archive) as archive:
        pack = SoundPack(archive)
        for name, seconds, layers in LOOPS:
            write_wave(name, make_loop(pack, name, seconds, layers))
        for name, seconds, excerpt in SHOTS:
            samples = taper(pack.decode(excerpt, seconds, 1), 0.012, 0.06)
            write_wave(name, match_level(samples, excerpt.rms, 0.15))


if __name__ == "__main__":
    main()
