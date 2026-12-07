"""Synthesize the companion's soft sleep breathing and import it when run in Unreal Editor."""

import array
import math
import random
import sys
import wave
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
MEDIA = ROOT / 'Saved' / 'PillowMedia'
NAME = 'S_CompanionSleep'
RATE = 22_050


def envelope(time, start, end):
    progress = min(1.0, max(0.0, (time - start) / (end - start)))
    return math.sin(math.pi * progress) ** 2


def generate():
    MEDIA.mkdir(parents=True, exist_ok=True)
    rng = random.Random(42918)
    fast = slow = phase = 0.0
    fast_mix = 1.0 - math.exp(-math.tau * 1480.0 / RATE)
    slow_mix = 1.0 - math.exp(-math.tau * 240.0 / RATE)
    pcm = array.array('h')
    for index in range(round(RATE * 6.4)):
        breath, sample = divmod(index, round(RATE * 3.2))
        time = sample / RATE
        inhale = envelope(time, 0.19, 1.16)
        exhale = envelope(time, 1.42, 2.88)
        murmur = envelope(time, 1.64, 2.48)
        noise = rng.uniform(-1.0, 1.0)
        fast += (noise - fast) * fast_mix
        slow += (noise - slow) * slow_mix
        phase += math.tau * (181.0 + 5.0 * breath - 5.0 * time + 2.0 * math.sin(time * 7.0)) / RATE
        voice = math.sin(phase) + 0.22 * math.sin(phase * 2.0) + 0.13 * math.sin(phase * 3.0)
        # A short soft hum during the exhale sits below the breath, like a quiet sleeping sigh.
        signal = (fast - slow) * (0.34 * inhale + 0.23 * exhale) + 0.045 * voice * murmur
        pcm.append(round(32767.0 * signal))
    if sys.byteorder != 'little':
        pcm.byteswap()
    path = MEDIA / f'{NAME}.wav'
    with wave.open(str(path), 'wb') as output:
        output.setnchannels(1)
        output.setsampwidth(2)
        output.setframerate(RATE)
        output.writeframes(pcm.tobytes())
    return path


def main():
    path = generate()
    try:
        import unreal
    except ModuleNotFoundError:
        print(path)
        return

    sys.path.insert(0, str(Path(__file__).resolve().parent))
    from CreateAssets import AUDIO, LIBRARY, import_asset

    sound = import_asset(path.name, AUDIO, NAME)
    sound.set_editor_property('sound_asset_compression_type', unreal.SoundAssetCompressionType.PCM)
    sound.set_editor_property('looping', True)
    if not LIBRARY.save_loaded_asset(sound, only_if_is_dirty=False):
        raise RuntimeError(f'Could not save {NAME}')
    unreal.log(f'PILLOW_STARS_COMPANION_SLEEP_READY {sound.get_path_name()}')


if __name__ == '__main__':
    main()
