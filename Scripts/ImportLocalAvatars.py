"""Import locally prepared VRMs into an ignored, opt-in Unreal asset folder."""

import json
import math
import os
from pathlib import Path
import sys

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
from ImportCompanionMotion import import_options, import_seat_pivot, read_pose_landmarks, set_properties


EDIT = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
ASSETS = unreal.AssetToolsHelpers.get_asset_tools()
GRAPH = unreal.MaterialEditingLibrary
PROJECT = Path(__file__).resolve().parents[1]
PREPARED = PROJECT / "Saved" / "AvatarRoster"
AVATARS = ("Eku", "Lime", "Chiffon", "Chocolat")
MATERIAL = "/Game/PillowStars/Companion/M_Companion"


def import_file(path, directory, name, asset_type, options=None):
    task = unreal.AssetImportTask()
    set_properties(task, filename=str(path), destination_path=directory, destination_name=name,
                   automated=True, replace_existing=True, save=False)
    if options:
        set_properties(task, factory=unreal.FbxFactory(), options=options, replace_existing_settings=True)
    ASSETS.import_asset_tasks([task])
    result = [asset for asset in task.get_objects() if isinstance(asset, asset_type)]
    if len(result) != 1 or result[0].get_path_name() != f"{directory}/{name}.{name}":
        raise RuntimeError(f"Import of {path} did not create a single local {asset_type.__name__}: {task.imported_object_paths}")
    return result[0]


def save(asset):
    if not EDIT.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError(f"Could not save {asset.get_path_name()}")


def assign_materials(mesh, source, folder, manifest):
    base = EDIT.load_asset(MATERIAL)
    texture_assets = {}
    slots = mesh.get_editor_property("materials")
    for index, slot in enumerate(slots):
        slot_name = str(slot.get_editor_property("material_slot_name"))
        # The FBX importer suffixes duplicate material names on submeshes.
        source_slot = "_".join(slot_name.split("_")[:2])
        entry = manifest[source_slot]
        filename = entry["filename"]
        if filename not in texture_assets:
            texture = import_file(source / filename, folder, Path(filename).stem, unreal.Texture2D)
            texture_assets[filename] = texture
            save(texture)
        name = f"MI_{source_slot}"
        instance_path = f"{folder}/{name}"
        instance = (EDIT.load_asset(instance_path) if EDIT.does_asset_exist(instance_path)
                    else ASSETS.create_asset(name, folder, unreal.MaterialInstanceConstant,
                                             unreal.MaterialInstanceConstantFactoryNew()))
        GRAPH.set_material_instance_parent(instance, base)
        GRAPH.set_material_instance_texture_parameter_value(instance, "CompanionBase", texture_assets[filename])
        GRAPH.set_material_instance_vector_parameter_value(instance, "CompanionTint", unreal.LinearColor(*entry["color"], 1.0))
        GRAPH.set_material_instance_scalar_parameter_value(instance, "CompanionAlphaCutoff", entry["cutoff"])
        save(instance)
        slot.set_editor_property("material_interface", instance)
        slots[index] = slot
    mesh.set_editor_property("materials", slots)


def import_avatar(avatar, *, rig_only=False):
    source = PREPARED / avatar
    folder = f"/Game/PillowStars/LocalAvatars/{avatar}"
    manifest = json.loads((source / "avatar_manifest.json").read_text(encoding="utf-8"))
    current = EDIT.load_asset(f"{folder}/CompanionRig") if EDIT.does_asset_exist(f"{folder}/CompanionRig") else None
    if rig_only:
        if not current:
            raise RuntimeError(f"{avatar} needs a full import first")
        from ImportCompanionExpressions import clip_endpoints
        clips = [EDIT.load_asset(f"{folder}/{name}") for name in manifest["clips"]]
        endpoints = clip_endpoints(current, clips)
        original_skeleton = current.get_editor_property("skeleton")
        original_bounds = current.get_bounds()
        materials = {str(slot.get_editor_property("material_slot_name")): slot.get_editor_property("material_interface")
                     for slot in current.get_editor_property("materials")}
    options = import_options(mesh=True, skeleton=current.get_editor_property("skeleton") if current else None)
    set_properties(options.skeletal_mesh_import_data, import_morph_targets=True, use_t0_as_ref_pose=False,
                   update_skeleton_reference_pose=False,
                   normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    mesh = import_file(source / "CompanionRig.fbx", folder, "CompanionRig", unreal.SkeletalMesh, options)
    skeleton = mesh.get_editor_property("skeleton")
    if not skeleton or not skeleton.get_path_name().startswith(folder + "/"):
        raise RuntimeError(f"{avatar} did not receive its own local skeleton")
    morphs = [target.get_name() for target in mesh.get_editor_property("morph_targets")]
    if "Blink" not in morphs or "CompanionSmile" not in morphs:
        raise RuntimeError(f"{avatar} needs authored open/closed eye and smile expressions: {morphs}")
    if rig_only:
        if skeleton != original_skeleton:
            raise RuntimeError(f"{avatar} changed skeleton during expression import")
        bounds = mesh.get_bounds()
        for field in ("origin", "box_extent"):
            if any(abs(getattr(getattr(bounds, field), axis) - getattr(getattr(original_bounds, field), axis)) > .01
                   for axis in "xyz"):
                raise RuntimeError(f"{avatar} changed mesh bounds during expression import")
        slots = mesh.get_editor_property("materials")
        if {str(slot.get_editor_property("material_slot_name")) for slot in slots} != materials.keys():
            raise RuntimeError(f"{avatar} changed material slots")
        for index, slot in enumerate(slots):
            slot.set_editor_property("material_interface", materials[str(slot.get_editor_property("material_slot_name"))])
            slots[index] = slot
        mesh.set_editor_property("materials", slots)
        for key, points in clip_endpoints(mesh, clips).items():
            if any(math.dist(points[bone], previous) > .1 for bone, previous in endpoints[key].items()):
                raise RuntimeError(f"{avatar} moved a motion endpoint at {key}")
        save(skeleton)
        save(mesh)
        report_path = source / "ue-import.json"
        if report_path.exists():
            previous = json.loads(report_path.read_text(encoding="utf-8"))
            previous["morphs"] = morphs
            report_path.write_text(json.dumps(previous, indent=2) + "\n", encoding="utf-8")
        unreal.log(f"{avatar} face verified. {morphs}; {len(endpoints)} unchanged motion endpoints.")
        return
    assign_materials(mesh, source, folder, manifest["materials"])
    report = {"mesh": mesh.get_path_name(), "skeleton": skeleton.get_path_name(), "morphs": morphs, "clips": {}}
    for name, timing in manifest["clips"].items():
        options = import_options(mesh=False, skeleton=skeleton)
        set_properties(options.anim_sequence_import_data,
                       animation_length=unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME,
                       use_default_sample_rate=manifest["fps"] == 30, custom_sample_rate=manifest["fps"],
                       snap_to_closest_frame_boundary=True, import_bone_tracks=True, import_custom_attribute=False,
                       import_uniform_scale=100.0, import_rotation=unreal.Rotator(yaw=90.0))
        clip = import_file(source / f"{name}.fbx", folder, name, unreal.AnimSequence, options)
        set_properties(clip, enable_root_motion=False, force_root_lock=False)
        intervals = unreal.AnimationLibrary.get_num_frames(clip)
        if intervals != timing["end_frame"] - timing["start_frame"]:
            raise RuntimeError(f"{avatar} {name} imported {intervals} animation intervals")
        if name == "SeatToBack":
            import_seat_pivot(clip, manifest["seat_pivot"], manifest["fps"])
        save(clip)
        first, _ = read_pose_landmarks(clip, mesh, 0)
        middle, _ = read_pose_landmarks(clip, mesh, intervals // 2)
        last, _ = read_pose_landmarks(clip, mesh, intervals)
        report["clips"][name] = {"intervals": intervals, "duration": unreal.AnimationLibrary.get_sequence_length(clip),
                                 "first_joints_cm": first, "middle_joints_cm": middle, "last_joints_cm": last}
    for asset in (skeleton, mesh):
        save(asset)
    (source / "ue-import.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    unreal.log(f"PILLOW_LOCAL_AVATAR_READY {avatar} {report}")


def main():
    if not (PROJECT / ".gitignore").read_text(encoding="utf-8").splitlines().count("/Content/PillowStars/LocalAvatars/"):
        raise RuntimeError("This importer requires its local content folder to be excluded from git")
    selected = os.getenv("PILLOW_LOCAL_AVATAR")
    if selected and selected not in AVATARS:
        raise ValueError(f"Unknown avatar {selected}")
    for avatar in ((selected,) if selected else AVATARS):
        import_avatar(avatar, rig_only=os.getenv("PILLOW_RIG_ONLY") == "1")


if __name__ == "__main__":
    main()
