"""Update Victoria's facial morphs without reimporting motion clips or materials."""

import json
import math
from pathlib import Path
import sys

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
from ImportCompanionMotion import (  # noqa: E402
    CLIPS, COMPANION, DESTINATION, RIG, SOURCE, SURFACES, import_rig, load, read_pose_landmarks, save,
)


def clip_endpoints(mesh, clips):
    return {
        (clip.get_name(), frame): read_pose_landmarks(clip, mesh, frame)[0]
        for clip in clips
        for frame in (0, unreal.AnimationLibrary.get_num_frames(clip))
    }


def main():
    rig_path = f"{DESTINATION}/{RIG}"
    original = load(rig_path, unreal.SkeletalMesh)
    skeleton_path = original.get_editor_property("skeleton").get_path_name()
    original_morphs = {morph.get_name() for morph in original.get_editor_property("morph_targets")}
    clips = [load(f"{DESTINATION}/{name}", unreal.AnimSequence) for name in (*CLIPS, "NaturalWalk")]
    before = clip_endpoints(original, clips)
    materials = {slot: load(f"{COMPANION}/MI_{slot}", unreal.MaterialInstanceConstant) for slot in SURFACES}
    manifest = json.loads((SOURCE / "motion_manifest.json").read_text(encoding="utf-8"))

    rig, skeleton, report = import_rig(materials, manifest.get("rig_bounds_cm"))
    if skeleton.get_path_name() != skeleton_path:
        raise RuntimeError("The facial morph import replaced the existing animation skeleton")
    expected = original_morphs | {"Blink", "CompanionSmile", "CompanionExcited", "CompanionMouthA",
                                  "CompanionMouthO", "CompanionRelax", "CompanionJoy", "CompanionBrow",
                                  "CompanionSqueeze", "CompanionOwo", "CompanionBlank", "CompanionWink",
                                  "CompanionPuff", "CompanionShy", "CompanionSparkle", "CompanionTear",
                                  "CompanionTease", "CompanionSmug", "CompanionHeart", "CompanionCat",
                                  "CompanionDizzy", "CompanionSweat"}
    if not expected.issubset(report["morph_targets"]):
        raise RuntimeError(f"The rig is missing facial morphs: {expected - set(report['morph_targets'])}")
    for endpoint, points in clip_endpoints(rig, clips).items():
        if any(math.dist(points[bone], previous) > .1 for bone, previous in before[endpoint].items()):
            raise RuntimeError(f"The facial reimport moved the motion endpoint {endpoint}")

    save(skeleton)
    save(rig)
    unreal.log(f"Companion face verified. {report['morph_targets']}; {len(before)} unchanged motion endpoints.")


if __name__ == "__main__":
    main()
