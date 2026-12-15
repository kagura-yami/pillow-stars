"""Regenerate only the shared lighting materials from the shipped base texture."""
from pathlib import Path
import sys

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
from ImportCompanion import LIBRARY, FOLDER, create_material, create_contact_material

if __name__ == "__main__":
    texture = LIBRARY.load_asset(FOLDER + "/T_00")
    if not texture:
        raise RuntimeError("Missing default companion texture")
    create_material(texture)
    create_contact_material()
    unreal.log("PILLOW_LIGHTING_READY")
