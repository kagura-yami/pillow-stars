"""Import the baked companion rig and transitions with UE's native FBX importer."""

import json
import math
from pathlib import Path

import unreal


COMPANION = "/Game/PillowStars/Companion"
DESTINATION = COMPANION + "/Motion"
SOURCE = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())) / "VRMCompanion" / "Motion"
RIG = "CompanionRig"
CLIPS = ("SeatToBack", "BackToSide", "SideToProne")
POSES = ("Seated", "Back", "Side", "Prone")
SURFACES = tuple(f"Surface_{index:02}" for index in range(16))
LANDMARKS = ("J_Bip_C_Hips", "J_Bip_C_Head", "J_Bip_L_Foot", "J_Bip_R_Foot")
LIBRARY = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()


def load(path, asset_type):
    asset = LIBRARY.load_asset(path)
    if not isinstance(asset, asset_type):
        raise RuntimeError(f"Expected {asset_type.__name__} at {path}")
    return asset


def save(asset):
    if not LIBRARY.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError(f"Could not save {asset.get_path_name()}")


def set_properties(target, **values):
    for name, value in values.items():
        target.set_editor_property(name, value)


def import_options(mesh, skeleton=None):
    options = unreal.FbxImportUI()
    kind = unreal.FBXImportType.FBXIT_SKELETAL_MESH if mesh else unreal.FBXImportType.FBXIT_ANIMATION
    set_properties(options, automated_import_should_detect_type=False, mesh_type_to_import=kind,
                   original_import_type=kind, import_as_skeletal=True, override_full_name=True,
                   import_mesh=mesh, import_animations=not mesh, create_physics_asset=False,
                   import_materials=False, import_textures=False, skeleton=skeleton)
    return options


def import_fbx(name, options, asset_type):
    task = unreal.AssetImportTask()
    set_properties(task, filename=str(SOURCE / (name + ".fbx")), destination_path=DESTINATION,
                   destination_name=name, factory=unreal.FbxFactory(), options=options,
                   automated=True, replace_existing=True, replace_existing_settings=True, save=False)
    TOOLS.import_asset_tasks([task])
    assets = [asset for asset in task.get_objects() if isinstance(asset, asset_type)]
    expected_path = f"{DESTINATION}/{name}.{name}"
    if len(assets) != 1 or assets[0].get_path_name() != expected_path:
        raise RuntimeError(f"Import of {name}.fbx must produce {expected_path}, got {task.imported_object_paths}")
    return assets[0]


def xyz(vector):
    return list((vector.x, vector.y, vector.z))


def assign_rig_materials(mesh, materials):
    slots = mesh.get_editor_property("materials")
    slot_names = [str(slot.get_editor_property("material_slot_name")) for slot in slots]
    if sorted(slot_names) != sorted(SURFACES):
        raise RuntimeError(f"The companion rig must have the 16 VRM surface slots, got {slot_names}")
    for index, name in enumerate(slot_names):
        slot = slots[index]
        slot.set_editor_property("material_interface", materials[name])
        # Reading a struct from Unreal's Python array returns a copy.
        slots[index] = slot
    mesh.set_editor_property("materials", slots)

    saved_slots = mesh.get_editor_property("materials")
    for name, slot in zip(slot_names, saved_slots, strict=True):
        if slot.get_editor_property("material_interface") != materials[name]:
            raise RuntimeError(f"Could not assign {name} to the companion rig")
    return slot_names


def import_rig(materials, source_bounds):
    existing_path = f"{DESTINATION}/{RIG}"
    existing = load(existing_path, unreal.SkeletalMesh) if LIBRARY.does_asset_exist(existing_path) else None
    options = import_options(mesh=True, skeleton=existing.get_editor_property("skeleton") if existing else None)
    set_properties(options.skeletal_mesh_import_data, import_morph_targets=True, use_t0_as_ref_pose=False,
                   update_skeleton_reference_pose=False,
                   normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    mesh = import_fbx(RIG, options, unreal.SkeletalMesh)
    skeleton = mesh.get_editor_property("skeleton")
    if not skeleton or not skeleton.get_path_name().startswith(DESTINATION + "/"):
        raise RuntimeError("The companion rig must use its own Skeleton asset in the Motion folder")

    slot_names = assign_rig_materials(mesh, materials)

    preview = unreal.new_object(unreal.SkeletalMeshComponent)
    preview.set_skeletal_mesh_asset(mesh)
    preview.set_bounds_scale(1.0)
    origin, extent, _ = unreal.SystemLibrary.get_component_bounds(preview)
    bounds = {"min": xyz(origin - extent), "max": xyz(origin + extent)}
    height = bounds["max"][2] - bounds["min"][2]
    if not all(math.isfinite(value) for values in bounds.values() for value in values) or not 120.0 <= height <= 200.0:
        raise RuntimeError(f"The rig must be in the project's centimeter scale, got {bounds}")
    if source_bounds:
        for axis, half_size in enumerate(xyz(extent)):
            source_size = source_bounds["max"][axis] - source_bounds["min"][axis]
            if abs(half_size * 2.0 - source_size) > 1.5:
                raise RuntimeError(f"Unreal rig bounds {bounds} do not match the Blender rig bounds {source_bounds}")
    morph_names = [target.get_name() for target in mesh.get_editor_property("morph_targets")]
    return mesh, skeleton, {"bounds_cm": bounds, "material_slots": slot_names, "morph_targets": morph_names}


def import_clip(name, skeleton, first_frame, last_frame, fps):
    options = import_options(mesh=False, skeleton=skeleton)
    # An animation-only FBX retains the armature's meter scale and -Y forward axis.
    set_properties(options.anim_sequence_import_data,
                   animation_length=unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME,
                   use_default_sample_rate=fps == 30, custom_sample_rate=fps,
                   snap_to_closest_frame_boundary=True, import_bone_tracks=True,
                   import_custom_attribute=False, import_uniform_scale=100.0,
                   import_rotation=unreal.Rotator(yaw=90.0))
    clip = import_fbx(name, options, unreal.AnimSequence)
    if clip.get_editor_property("skeleton") != skeleton:
        raise RuntimeError(f"{name} did not import using the companion Skeleton")
    set_properties(clip, enable_root_motion=False, force_root_lock=False)
    length = unreal.AnimationLibrary.get_sequence_length(clip)
    frame_count = unreal.AnimationLibrary.get_num_frames(clip)
    expected_frames = last_frame - first_frame
    if expected_frames <= 0 or frame_count != expected_frames or abs(length - expected_frames / fps) > 0.001:
        raise RuntimeError(f"{name} has {frame_count} intervals / {length:.4f} s, expected {expected_frames} at {fps} FPS")
    if not unreal.AnimationLibrary.get_animation_track_names(clip):
        raise RuntimeError(f"{name} has no animated bones")
    return clip, {"source_first_frame": first_frame, "source_last_frame": last_frame,
                  "first_seconds": 0.0, "last_seconds": length, "sampled_keys": frame_count + 1}


def import_seat_placement(clip, samples, fps):
    library = unreal.AnimationLibrary
    if len(samples) != library.get_num_frames(clip) + 1:
        raise RuntimeError("Bed placement must supply one sample per seat animation key")
    times = [frame / fps for frame in range(len(samples))]
    curve_type = unreal.RawCurveTrackTypes.RCT_FLOAT
    for name, values in zip(("PillowBedShift", "PillowBedTurn"), zip(*samples, strict=True), strict=True):
        if values[0] != 0.0 or values[-1] != 1.0 or any(a > b for a, b in zip(values, values[1:])):
            raise RuntimeError(f"{name} must increase monotonically from zero to one")
        if library.does_curve_exist(clip, name, curve_type):
            library.remove_curve(clip, name)
        library.add_curve(clip, name, curve_type)
        library.add_float_curve_keys(clip, name, times, values)


def validate_pose_bounds(pose_bounds):
    for name in POSES:
        lower, upper = pose_bounds[name]["min"], pose_bounds[name]["max"]
        dimensions = [end - start for start, end in zip(lower, upper)]
        if len(lower) != 3 or len(upper) != 3 or any(not math.isfinite(size) or size <= 0.0 for size in dimensions):
            raise RuntimeError(f"{name} must have finite three-axis source bounds in centimeters")
        if name != "Seated" and (not 145.0 <= dimensions[0] <= 180.0 or abs(lower[2]) > 1.0):
            unreal.log_warning(f"{name} source pose needs contact review: length {dimensions[0]:.2f} cm, bottom {lower[2]:.2f} cm")


def read_pose_landmarks(clip, mesh, frame):
    options = unreal.AnimPoseEvaluationOptions()
    set_properties(options, optional_skeletal_mesh=mesh, should_retarget=False)
    evaluator = unreal.AnimPoseExtensions
    pose = evaluator.get_anim_pose_at_frame(clip, frame, options)
    bone_names = {str(name) for name in evaluator.get_bone_names(pose)}
    if not all(name in bone_names for name in LANDMARKS):
        raise RuntimeError(f"{clip.get_name()} is missing the hips, head or foot landmarks at frame {frame}")
    landmarks = {
        name: xyz(evaluator.get_bone_pose(pose, name, unreal.AnimPoseSpaces.WORLD).translation)
        for name in LANDMARKS
    }
    hips = evaluator.get_bone_pose(pose, LANDMARKS[0], unreal.AnimPoseSpaces.WORLD)
    ref_hips = evaluator.get_ref_bone_pose(pose, LANDMARKS[0], unreal.AnimPoseSpaces.WORLD)
    return landmarks, {"hips_scale": xyz(hips.scale3d), "reference_hips_scale": xyz(ref_hips.scale3d)}


def validate_imported_poses(clip_reports, pose_bounds):
    previous_end = None
    for name, start, end in zip(CLIPS, POSES[:-1], POSES[1:]):
        clip = clip_reports[name]
        for sample, pose in (("first", start), ("last", end)):
            points = clip[sample + "_landmarks_cm"]
            scale = clip[sample + "_scale"]
            if not all(math.isclose(actual, reference, rel_tol=0.01, abs_tol=0.01)
                       for actual, reference in zip(scale["hips_scale"], scale["reference_hips_scale"])):
                raise RuntimeError(f"{name} {sample} sample has a different scale from the rig bind pose")
            bounds = pose_bounds[pose]
            if any(value < lower - 2.0 or value > upper + 2.0 for point in points.values()
                   for value, lower, upper in zip(point, bounds["min"], bounds["max"])):
                raise RuntimeError(f"{name} {sample} sample moved outside the source {pose} bounds")
            head_x = points["J_Bip_C_Head"][0]
            feet_x = min(points["J_Bip_L_Foot"][0], points["J_Bip_R_Foot"][0])
            if feet_x - head_x < (15.0 if pose == "Seated" else 90.0):
                raise RuntimeError(f"{name} {sample} sample has incorrect units or feet direction")

        start_points = clip["first_landmarks_cm"]
        if previous_end and any(math.dist(previous_end[bone], point) > 0.25 for bone, point in start_points.items()):
            raise RuntimeError(f"{name} starts at a different pose from the previous clip's last key")
        previous_end = clip["last_landmarks_cm"]


def configure_motion_material():
    master = load(COMPANION + "/M_Companion", unreal.Material)
    if not (master.get_editor_property("used_with_skeletal_mesh")
            and master.get_editor_property("used_with_morph_targets")):
        set_properties(master, used_with_skeletal_mesh=True, used_with_morph_targets=True)
        unreal.MaterialEditingLibrary.recompile_material(master)
        save(master)


def main():
    manifest = json.loads((SOURCE / "motion_manifest.json").read_text(encoding="utf-8"))
    fps = int(manifest["fps"])
    if fps <= 0:
        raise RuntimeError("The motion manifest must define a positive frame rate")
    pose_bounds = manifest["pose_bounds_cm"]
    validate_pose_bounds(pose_bounds)
    for name in (RIG, *CLIPS):
        if not (SOURCE / (name + ".fbx")).is_file():
            raise FileNotFoundError(SOURCE / (name + ".fbx"))

    materials = {slot: load(f"{COMPANION}/MI_{slot}", unreal.MaterialInstanceConstant) for slot in SURFACES}
    mesh, skeleton, rig_report = import_rig(materials, manifest.get("rig_bounds_cm"))
    clips = []
    clip_reports = {}
    for name in CLIPS:
        frame_range = manifest["clips"][name]
        clip, clip_reports[name] = import_clip(name, skeleton, frame_range["start_frame"], frame_range["end_frame"], fps)
        last_frame = clip_reports[name]["sampled_keys"] - 1
        clip_reports[name]["first_landmarks_cm"], clip_reports[name]["first_scale"] = read_pose_landmarks(clip, mesh, 0)
        clip_reports[name]["last_landmarks_cm"], clip_reports[name]["last_scale"] = read_pose_landmarks(clip, mesh, last_frame)
        clips.append(clip)

    validate_imported_poses(clip_reports, pose_bounds)
    import_seat_placement(clips[0], manifest["seat_placement"], fps)
    configure_motion_material()
    for asset in (skeleton, mesh, *clips):
        save(asset)
    report = {"rig": rig_report, "skeleton": skeleton.get_path_name(), "fps": fps,
              "clips": clip_reports, "source_pose_bounds_cm": pose_bounds}
    (SOURCE / "ue-import-report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    unreal.log(f"Imported {mesh.get_path_name()} and {len(clips)} companion transitions: {report}")


if __name__ == "__main__":
    main()
