"""Import the prepared sound pack without rebuilding materials or input assets."""

from pathlib import Path
import sys
import wave

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
from CreateAssets import AUDIO, LIBRARY, import_asset


PREPARED = Path(__file__).resolve().parents[1] / "Saved" / "PillowSoundPack" / "Prepared"
LOOPS = ("S_Rain", "S_Ocean", "S_Brook", "S_Crickets", "S_Campfire", "S_ForestWind")
ONE_SHOTS = (
    "S_DoorOpen", "S_DoorClose", "S_FootstepWood1", "S_FootstepWood2", "S_FootstepWood3",
    "S_PetStroke", "S_ClothTouch", "S_PageTurn",
)


def main():
    for name in LOOPS + ONE_SHOTS:
        with wave.open(str(PREPARED / f"{name}.wav"), "rb") as source:
            channels = 2 if name in LOOPS else 1
            if source.getnchannels() != channels or source.getsampwidth() != 2 or source.getframerate() != 44_100:
                raise ValueError(f"Unexpected WAV format for {name}")

    for name in LOOPS + ONE_SHOTS:
        looping = name in LOOPS
        sound = import_asset(name + ".wav", AUDIO, name, PREPARED)
        if not isinstance(sound, unreal.SoundWave):
            raise TypeError(f"Expected a SoundWave for {name}")
        sound.set_editor_property(
            "sound_asset_compression_type",
            unreal.SoundAssetCompressionType.ADPCM if looping else unreal.SoundAssetCompressionType.PCM,
        )
        sound.set_editor_property("looping", looping)
        if not LIBRARY.save_loaded_asset(sound, only_if_is_dirty=False):
            raise RuntimeError(f"Could not save {sound.get_path_name()}")
        unreal.log(f"PILLOW_SOUND_PACK_IMPORTED {name} {sound.get_editor_property('duration'):.2f}s looping={looping}")


if __name__ == "__main__":
    main()
