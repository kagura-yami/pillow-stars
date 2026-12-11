"""Generate loopable audio and the panel font."""

from pathlib import Path
import os
import re
import wave
from functools import lru_cache
from urllib.request import urlopen

import numpy as np
from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont


ROOT = Path(__file__).resolve().parents[1]
MEDIA = ROOT / "Saved" / "PillowMedia"
MEDIA.mkdir(parents=True, exist_ok=True)
RATE = 44_100
RNG = np.random.default_rng(43891)
NOTO = "https://raw.githubusercontent.com/notofonts/noto-cjk/main/Sans/"


@lru_cache(maxsize=8)
def frequencies(count):
    return np.fft.rfftfreq(count, 1 / RATE)


def filtered_noise(count, response):
    signal = RNG.normal(0, 1, count)
    spectrum = np.fft.rfft(signal) * response(frequencies(count))
    spectrum[0] = 0
    filtered = np.fft.irfft(spectrum, n=count)
    return filtered / np.sqrt(np.mean(filtered ** 2))


def fade_in_out(time, length, attack, decay):
    return np.minimum(np.minimum(time / attack, (length - time) / decay), 1.0).clip(0, 1) ** 2


def write_wave(name, signal):
    with wave.open(str(MEDIA / (name + ".wav")), "wb") as output:
        output.setnchannels(1)
        output.setsampwidth(2)
        output.setframerate(RATE)
        output.writeframes((signal.clip(-1, 1) * 32767).astype("<i2").tobytes())


def tracks():
    count = 14 * RATE
    time = np.arange(count) / RATE
    noise = filtered_noise(count, lambda f: 1 / np.sqrt(1 + (f / 9500) ** 6))
    write_wave("S_WhiteNoise", 0.061 * noise)

    shower = filtered_noise(count, lambda f: (f / (f + 400)) / np.sqrt(1 + (f / 2900) ** 4))
    air = filtered_noise(count, lambda f: (f / (f + 90)) / np.sqrt(1 + (f / 650) ** 6))
    weather = (0.046 * shower + 0.024 * air) * (0.85 + 0.15 * np.cos(2 * np.pi * time / 7))
    for _ in range(96):
        offset = int(RNG.integers(count))
        length = int(RNG.uniform(0.018, 0.053) * RATE)
        t = np.arange(length) / RATE
        pulse = np.sin(2 * np.pi * (RNG.uniform(950, 3500) * t - 4500 * t * t))
        envelope = np.minimum(t / 0.002, 1) * np.exp(-120 * t)
        weather[(offset + np.arange(length)) % count] += RNG.uniform(0.006, 0.029) * pulse * envelope
    write_wave("S_Rain", weather)

    growl = filtered_noise(count, lambda f: 1 / np.sqrt((1 + (f / 220) ** 6) * (1 + (52 / (f + 1)) ** 6)))
    thrust = (0.52 + 0.48 * np.sin(2 * np.pi * 24 * time)) ** 2
    breathing = (0.58 + 0.42 * np.sin(2 * np.pi * time * 4 / 14)) ** 1.4
    harmonics = np.sin(2 * np.pi * 48 * time) + 0.52 * np.sin(2 * np.pi * 96 * time)
    write_wave("S_Purr", 0.061 * (growl * 0.64 + harmonics * 0.36) * thrust * breathing)

    length = 4.0
    t = np.arange(int(RATE * length)) / RATE
    chime = np.zeros_like(t)
    for frequency, offset in [(293.66, 0.08), (369.99, 0.54), (440.0, 1.08)]:
        local = (t - offset).clip(0)
        partial = np.sin(2 * np.pi * frequency * local) + 0.13 * np.sin(4 * np.pi * frequency * local)
        chime += 0.043 * partial * np.minimum(local / 0.19, 1) * np.exp(-2.1 * local)
    write_wave("S_Goodnight", chime * fade_in_out(t, length, 0.045, 0.85))


def panel_font(medium_source=None):
    target = ROOT / "Content" / "Fonts"
    target.mkdir(parents=True, exist_ok=True)
    original = MEDIA / "NotoSansCJKsc-Regular.otf"
    if not original.exists():
        with urlopen(NOTO + "OTF/SimplifiedChinese/NotoSansCJKsc-Regular.otf", timeout=60) as response:
            original.write_bytes(response.read())
    source_chars = set()
    for file in (ROOT / "Source").rglob("*.cpp"):
        source_chars.update(re.findall(r"[^\x00-\x7f]", file.read_text(encoding="utf-8-sig")))
    glyphs = "".join(sorted(source_chars)) + "".join(map(chr, range(32, 127)))

    def write_subset(source, output, style):
        font = TTFont(source)
        options = subset.Options()
        options.name_IDs = ["*"]
        subsetter = subset.Subsetter(options=options)
        subsetter.populate(text=glyphs)
        subsetter.subset(font)
        if style == "Medium":
            instantiateVariableFont(font, {"wght": 500}, inplace=True)
        names = {1: "Pillow Sans", 2: style, 3: f"Pillow Sans {style} 1.0", 4: f"Pillow Sans {style}",
                 6: f"PillowSans-{style}", 16: "Pillow Sans", 17: style}
        for record in font["name"].names:
            if record.nameID in names:
                record.string = names[record.nameID].encode(record.getEncoding())
        font.save(output)

    write_subset(original, target / "PillowSans.otf", "Regular")
    medium_source = medium_source or Path(os.environ.get("WINDIR", "C:/Windows")) / "Fonts" / "NotoSansSC-VF.ttf"
    if medium_source.is_file():
        write_subset(medium_source, target / "PillowSans-Medium.ttf", "Medium")
    license_path = target / "OFL-Noto.txt"
    if not license_path.exists():
        with urlopen(NOTO + "LICENSE", timeout=30) as response:
            license_path.write_bytes(response.read())


if __name__ == "__main__":
    tracks()
    panel_font()
    print(MEDIA)
