"""Retarget the baked companion clips to a locally supplied VRM 0 avatar."""

import argparse
import json
from pathlib import Path
import struct
import sys
from tempfile import TemporaryDirectory

import bpy
from mathutils import Matrix, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
from BakeCompanionMotion import export_fbx
from EkuExpressions import apply_eku_expressions


CLIPS = ("SeatToBack", "BackToSide", "SideToProne", "NaturalWalk")
HIPS = "J_Bip_C_Hips"
HEAD = "J_Bip_C_Head"
JOINTS = (HIPS, HEAD, "J_Bip_L_Foot", "J_Bip_R_Foot", "J_Bip_L_Hand", "J_Bip_R_Hand")
TEXTURE_LIMIT = 1024


def read_vrm(path):
    data = path.read_bytes()
    magic, version, size, json_bytes, chunk_type = struct.unpack_from("<4s4I", data)
    if (magic, version, size, chunk_type) != (b"glTF", 2, len(data), 0x4E4F534A):
        raise ValueError(f"Expected a glTF 2 container at {path}")
    boundary = 20 + json_bytes
    return json.loads(data[20:boundary]), data[boundary:]


def semantic_names(document):
    return {
        entry["bone"]: document["nodes"][entry["node"]]["name"]
        for entry in document["extensions"]["VRM"]["humanoid"]["humanBones"]
    }


def select_only(obj):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj


def read_source_action(filename, timeline):
    prior = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=str(filename))
    imported = set(bpy.data.objects) - prior
    rig, = (obj for obj in imported if obj.type == "ARMATURE")
    scene = bpy.context.scene
    if timeline is None:
        result = {bone.name: bone.matrix_local.copy() for bone in rig.data.bones}
    else:
        first = round(rig.animation_data.action.frame_range[0])
        result = []
        for frame in range(first, first + timeline):
            scene.frame_set(frame)
            result.append({bone.name: bone.matrix.copy() for bone in rig.pose.bones})
    for obj in imported:
        bpy.data.objects.remove(obj, do_unlink=True)
    return result


def export_textures(document, binary, output):
    materials = {}
    textures = {}
    view_bytes = memoryview(binary)[8:]
    material_props = document["extensions"]["VRM"].get("materialProperties", [])
    for index, material in enumerate(document["materials"]):
        surface = material_props[index] if index < len(material_props) else {}
        pbr = material.get("pbrMetallicRoughness", {})
        diffuse = pbr.get("baseColorTexture", {}).get("index")
        image_index = surface.get("textureProperties", {}).get("_MainTex", diffuse)
        if image_index not in textures:
            filename = f"T_{len(textures):02}.png"
            path = output / filename
            if image_index is None:
                image = bpy.data.images.new(filename, width=1, height=1)
                image.pixels = (1, 1, 1, 1)
            else:
                image_info = document["images"][document["textures"][image_index]["source"]]
                view = document["bufferViews"][image_info["bufferView"]]
                start = view.get("byteOffset", 0)
                extension = ".jpg" if image_info["mimeType"] == "image/jpeg" else ".png"
                with TemporaryDirectory(dir=output) as temporary:
                    unpacked = Path(temporary) / ("texture" + extension)
                    unpacked.write_bytes(view_bytes[start:start + view["byteLength"]])
                    image = bpy.data.images.load(str(unpacked), check_existing=False)
                    width, height = image.size
                    ratio = min(1.0, TEXTURE_LIMIT / max(width, height))
                    if ratio < 1.0:
                        image.scale(round(width * ratio), round(height * ratio))
                    image.filepath_raw = str(path)
                    image.file_format = "PNG"
                    image.save()
            if image_index is None:
                image.filepath_raw = str(path)
                image.file_format = "PNG"
                image.save()
            bpy.data.images.remove(image)
            textures[image_index] = filename

        alpha = material.get("alphaMode", "OPAQUE")
        cutoff = material.get("alphaCutoff", .5) if alpha == "MASK" else (.32 if alpha == "BLEND" else 0)
        tint = surface.get("vectorProperties", {}).get("_Color", pbr.get("baseColorFactor", (1, 1, 1, 1)))
        materials[f"Surface_{index:02}"] = {"filename": textures[image_index], "color": tint[:3], "cutoff": cutoff}
    return materials


def bake_expressions(mesh, mesh_index, presets):
    keys = mesh.data.shape_keys
    if not keys:
        return
    basis = [point.co.copy() for point in keys.key_blocks[0].data]

    def bound_shapes(preset):
        return [(keys.key_blocks[entry["index"] + 1], entry["weight"] / 100.0)
                for entry in presets.get(preset, ()) if entry["mesh"] == mesh_index]

    def first_shape(*names, weight=1.0):
        return next(([(keys.key_blocks[name], weight)] for name in names if name in keys.key_blocks), [])

    # "fun" means surprise on three of the local rigs. Eku's "joy" opens the
    # mouth fully. Only keep the appropriate region of each VRM expression.
    smile_shapes = first_shape("mouth_smile", "mouth_smile_1", "mouth_ω") or [
        (shape, weight) for shape, weight in bound_shapes("fun") if shape.name.startswith("mouth_")]
    expressions = {
        "Blink": bound_shapes("blink"),
        "CompanionSmile": smile_shapes,
        "CompanionMouthA": bound_shapes("a"),
        "CompanionMouthO": bound_shapes("o"),
        "CompanionJoy": first_shape("eye_smile_1", "eye_happy")
                        + first_shape("eyebrow_smile", "eyebrow_fun", weight=.55),
        "CompanionRelax": first_shape("eye_sleepy", "eye_sleepy_1", "eye_relax"),
        "CompanionBrow": first_shape("eyebrow_up", "eyebrow_confuse_1"),
    }
    # Work with authored face keys, not the complete list of costume/shape sliders.
    # Different exporters keep different MMD aliases even within this same roster.
    if expressions["Blink"] and "mouth_ω" in keys.key_blocks:
        cat_mouth = first_shape("mouth_ω")
        smile_brow = first_shape("eyebrow_smile", "eyebrow_fun", weight=.57)
        worry = first_shape("eyebrow_trouble", "eyebrow_sad", "eyebrow_sad_1", weight=.70)
        up = first_shape("eyebrow_up", "eyebrow_confuse_1", weight=.60)
        # Full-face blush overlays require alpha blending. Pick the cheek decals
        # that keep their intended outline on the mobile masked material.
        shy = first_shape("Option_hoppe", "extra_shy_2")
        squint = first_shape("eye_jitome_1", "jitome_1", "eye_jito_1", weight=.66)
        squeeze = first_shape("eye_><", "Option_><")
        round_eyes = first_shape("eye_surprise", weight=.85) + first_shape("eye_big", weight=.32)
        big_eyes = round_eyes or first_shape("eye_uruuru", weight=.65)
        astonished = first_shape("eye_OO", "Option_hachume", "はちゅ目")
        small_mouth = first_shape("mouth_o", "mouth_o_small", "mouth_O", "mouth_o_1", weight=.62)
        blush_smile = first_shape("eye_smile_1")
        wink = first_shape("eye_smile_1_L", "ウィンク２") or bound_shapes("blink_l")
        puff = first_shape("cheek_puku-", "Option_cheek_puku-", "face_cheek_puku_R")
        expressions.update({
            "CompanionSqueeze": squeeze + smile_brow + cat_mouth,
            "CompanionOwo": big_eyes + up + cat_mouth,
            "CompanionBlank": astonished + up + small_mouth,
            "CompanionWink": wink + smile_brow + first_shape("mouth_ω_open_1", "mouth_ω_open", "mouth_ω"),
            "CompanionPuff": puff + squint + first_shape("mouth_puku-", "mouth_angry", weight=.84)
                             + first_shape("eyebrow_angry_1", "eyebrow_down", weight=.57),
            "CompanionShy": shy + blush_smile + worry + smile_shapes,
            "CompanionSparkle": first_shape("星目", "eye_uruuru") + smile_brow
                                + first_shape("mouth_wa", "mouth_a_1", weight=.60),
            "CompanionTear": first_shape("Option_tear_1", "extra_tear_1") + worry
                             + first_shape("eye_sad", "eye_uruuru", weight=.68)
                             + first_shape("mouth_Λ_1", "mouth_Λ", "mouth_angry", weight=.60),
            "CompanionTease": first_shape("eye_smile_1_R", "ｳｨﾝｸ２右") + up
                              + first_shape("mouth_tehepero_1", "mouth_tehepero_1_L", "mouth_yaeba_2_L"),
            "CompanionSmug": squint + first_shape("mouth_grin_L", "mouth_ω", weight=.72)
                             + first_shape("eyebrow_up_L", "eyebrow_tsuri", weight=.55),
        })
        for name, eye, features in [
            ("CompanionHeart", first_shape("はぁと"), smile_brow + cat_mouth),
            ("CompanionDizzy", first_shape("Option_guruguru", "eye_guruguru"),
             worry + first_shape("mouth_~□", "mouth_~□_1", weight=.70)),
            ("CompanionSweat", first_shape("Option_sweat_1"), worry + squint + first_shape("mouth_straight")),
            ("CompanionCat", first_shape("eye_pupil_cat"), cat_mouth + smile_brow),
        ]:
            if eye:
                expressions[name] = eye + features
    targets = {}
    for name, shapes in expressions.items():
        if not shapes:
            continue
        target = [point.copy() for point in basis]
        for shape, weight in shapes:
            for index, vertex in enumerate(shape.data):
                target[index] += (vertex.co - basis[index]) * weight
        targets[name] = target
    if "extra_shy_2" in keys.key_blocks:
        apply_eku_expressions(mesh, basis, targets)
    for shape in reversed(list(keys.key_blocks)):
        mesh.shape_key_remove(shape)
    if targets:
        mesh.shape_key_add(name="Basis")
        for name, target in targets.items():
            shape = mesh.shape_key_add(name=name, from_mix=False)
            shape.value = 0.0
            for vertex, position in zip(shape.data, target, strict=True):
                vertex.co = position


def normalize_rig(rig, meshes, names, canonical, source_bind):
    for humanoid, original in names.items():
        if humanoid in canonical:
            rig.data.bones[original].name = canonical[humanoid]
    hip_height = rig.data.bones[HIPS].head_local.z
    floor = min((mesh.matrix_local @ vertex.co).z for mesh in meshes for vertex in mesh.data.vertices)
    if hip_height - floor < .3:
        raise ValueError("The avatar rest pose needs a valid standing hip height")
    scale = source_bind[HIPS].translation.z / (hip_height - floor)
    transform = Matrix.Scale(scale, 4)
    transform.translation = Vector((0, 0, -floor * scale))
    select_only(rig)
    bpy.ops.object.mode_set(mode="EDIT")
    for bone in rig.data.edit_bones:
        bone.head = transform @ bone.head
        bone.tail = transform @ bone.tail
    root = rig.data.edit_bones.get("Root")
    if root is None:
        originals = [bone for bone in rig.data.edit_bones if bone.parent is None]
        root = rig.data.edit_bones.new("Root")
        root.head = (0, 0, 0)
        root.tail = (0, 0, .10)
        for bone in originals:
            bone.parent = root
    bpy.ops.object.mode_set(mode="OBJECT")
    for mesh in meshes:
        mesh.data.transform(transform @ mesh.matrix_local, shape_keys=True)
        mesh.matrix_local = Matrix.Identity(4)


def import_avatar(path, output, canonical, source_bind, *, rig_only=False):
    document, binary = read_vrm(path)
    metadata = document["extensions"]["VRM"]
    materials = {} if rig_only else export_textures(document, binary, output)
    with TemporaryDirectory(dir=output) as temporary:
        glb = Path(temporary) / "avatar.glb"
        glb.write_bytes(path.read_bytes())
        bpy.ops.import_scene.gltf(filepath=str(glb))
    rig, = (obj for obj in bpy.context.scene.objects if obj.type == "ARMATURE")
    meshes = [bpy.data.objects[node["name"]] for node in document["nodes"] if "mesh" in node and "skin" in node]
    if not meshes or any(mesh.parent != rig for mesh in meshes):
        raise ValueError("Expected one rig and its skinned meshes")
    for index, material in enumerate(document["materials"]):
        imported = bpy.data.materials.get(material["name"])
        if imported:
            imported.name = f"Surface_{index:02}"
    presets = {group["presetName"]: group.get("binds", ()) for group in metadata["blendShapeMaster"]["blendShapeGroups"]}
    for mesh in meshes:
        node, = (node for node in document["nodes"] if node.get("name") == mesh.name and "mesh" in node)
        bake_expressions(mesh, node["mesh"], presets)

    normalize_rig(rig, meshes, semantic_names(document), canonical, source_bind)
    # Preserve the face morphs and reduce the heavier costumes/accessories for mobile XR.
    for mesh in meshes:
        if mesh.data.shape_keys or len(mesh.data.polygons) < 1600:
            continue
        select_only(mesh)
        modifier = mesh.modifiers.new("Mobile geometry", "DECIMATE")
        modifier.ratio = .55
        bpy.ops.object.modifier_apply(modifier=modifier.name)
    return rig, meshes, materials


def list_in_parent_order(rig):
    chain = list(rig.pose.bones)
    order = sorted(chain, key=lambda bone: len(bone.parent_recursive))
    return [(bone, bone.bone.matrix_local.copy(),
             bone.parent.bone.matrix_local.inverted_safe() @ bone.bone.matrix_local if bone.parent else None)
            for bone in order]


def bed_accessories(rig):
    def category(bone):
        name = bone.name.lower()
        if name.startswith("tail"):
            return "tail"
        if name.startswith(("hair_tail", "hair_back", "hair_side", "backhair", "sidehair")):
            return "hair"
        return None

    roots = {}
    for bone in rig.data.bones:
        kind = category(bone)
        if not kind or (bone.parent and category(bone.parent) == kind):
            continue
        tip = max((item.tail_local for item in [bone, *bone.children_recursive]),
                  key=lambda point: (point - bone.head_local).length_squared)
        if (tip - bone.head_local).length < .10:
            continue
        roots[bone.name] = (kind, bone.matrix_local.inverted_safe() @ tip)
    return roots


def keep_accessory_on_bed(matrix, rest, accessory, reclined):
    kind, tip = accessory
    origin = matrix.translation
    end = matrix @ tip
    direction = end - origin
    if kind == "tail":
        desired = Vector((.78, -.46, .10))
        weight = 1.0
    elif end.z < .06 and reclined > 0.0:
        # Let long locks rest against the mattress instead of following the neck below it.
        desired = Vector((direction.x, direction.y, 0))
        if desired.length < .05:
            desired = Vector((1.0 if rest.translation.x > 0.0 else -1.0, -.30, 0))
        level = max(-.85, min(.85, (.06 - origin.z) / direction.length))
        desired.normalize()
        desired.z = level / (1.0 - level * level) ** .5
        weight = reclined
    else:
        return matrix
    turn = direction.rotation_difference(desired)
    swivel = Matrix.Identity(3).to_quaternion().slerp(turn, weight).to_matrix().to_4x4()
    swivel.translation = origin - swivel.to_3x3() @ origin
    return swivel @ matrix


def set_pose(order, source_bind, sample, lift, accessories):
    posed = {}
    head_offset = sample[HEAD].translation - sample[HIPS].translation
    level = max(0.0, min(1.0, (head_offset.xy.length - .27) / .13))
    reclined = level * level * (3.0 - 2.0 * level)
    for bone, rest, local in order:
        name = bone.name
        parent = bone.parent
        inherited = posed[parent.name] @ local if parent else rest.copy()
        if name in source_bind and name in sample:
            delta = sample[name].to_quaternion() @ source_bind[name].to_quaternion().inverted()
            matrix = (delta @ rest.to_quaternion()).to_matrix().to_4x4()
            matrix.translation = inherited.translation
            if name in ("Root", HIPS):
                matrix.translation = sample[name].translation + Vector((0, 0, lift))
        else:
            matrix = inherited
        if name in accessories:
            matrix = keep_accessory_on_bed(matrix, rest, accessories[name], reclined)
        if parent:
            bone.matrix_basis = bone.bone.convert_local_to_pose(matrix, rest, parent_matrix=posed[parent.name],
                                                               parent_matrix_local=parent.bone.matrix_local, invert=True)
        else:
            bone.matrix_basis = bone.bone.convert_local_to_pose(matrix, rest, invert=True)
        posed[name] = matrix
    return posed


def mesh_points(meshes):
    context = bpy.context.evaluated_depsgraph_get()
    for obj in meshes:
        for vert in obj.evaluated_get(context).data.vertices:
            yield vert.co


def support_vertices(meshes, kind):
    def belongs(group):
        if kind == "floor":
            return group.endswith(("_Foot", "_ToeBase"))
        return group.startswith("J_Bip_") and group.endswith((
            "_Hips", "_Spine", "_Chest", "_UpperChest", "_Shoulder", "_UpperLeg", "_LowerLeg",
        ))

    result = []
    for mesh in meshes:
        groups = {group.index for group in mesh.vertex_groups if belongs(group.name)}
        vertices = [vertex.index for vertex in mesh.data.vertices
                    if sum(group.weight for group in vertex.groups if group.group in groups) > .6]
        if vertices:
            result.append((mesh, vertices))
    if not result:
        raise ValueError(f"The imported avatar has no usable {kind} support vertices")
    return result


def floor_lift(name, supported, source):
    context = bpy.context.evaluated_depsgraph_get()
    def points():
        for mesh, indices in supported:
            vertices = mesh.evaluated_get(context).data.vertices
            yield from (vertices[index].co for index in indices)

    if name == "NaturalWalk":
        return max(-.12, min(.12, .004 - min(point.z for point in points())))
    # In seated/transfer poses the shins may hang below the mattress ahead of the edge.
    # Loose hair, animal tails and ears do not support the character's body weight.
    forward = max(.15, min(.7, (source[HIPS].translation.z - source[HEAD].translation.z + .45) * 1.7))
    lift = .008 - min(point.z + max(0, point.y - forward) * 4.1 for point in points())
    limit = .055 if forward < .20 else .12
    return max(-limit, min(limit, lift))


def probe(meshes, rig, path):
    points = [Vector((point.y, -point.x, point.z)) * 100.0 for point in mesh_points(meshes)]
    lower = [min(point[axis] for point in points) for axis in range(3)]
    upper = [max(point[axis] for point in points) for axis in range(3)]
    joints = {name: list(rig.pose.bones[name].head) for name in JOINTS}
    path.write_text(json.dumps({"min": lower, "max": upper, "joints_m": joints}, indent=2), encoding="utf-8")


def bake_clip(name, rig, meshes, bind, source, output):
    scene = bpy.context.scene
    scene.frame_start, scene.frame_end = 1, len(source)
    order = list_in_parent_order(rig)
    rig.animation_data_clear()
    previous_rotation = {}
    corrections = {}
    accessories = bed_accessories(rig) if name != "NaturalWalk" else {}
    support = support_vertices(meshes, "floor" if name == "NaturalWalk" else "bed")
    for index in range(0, len(source), 3):
        scene.frame_set(index + 1)
        set_pose(order, bind, source[index], 0.0, accessories)
        bpy.context.view_layer.update()
        corrections[index] = floor_lift(name, support, source[index])
    end = len(source) - 1
    if end not in corrections:
        set_pose(order, bind, source[end], 0.0, accessories)
        bpy.context.view_layer.update()
        corrections[end] = floor_lift(name, support, source[end])
    for index, sample in enumerate(source):
        scene.frame_set(index + 1)
        first = index - index % 3
        last = min(first + 3, end)
        fraction = 0.0 if first == last else (index - first) / (last - first)
        lift = (1 - fraction) * corrections[first] + fraction * corrections[last]
        set_pose(order, bind, sample, lift, accessories)
        for bone, _, _ in order:
            # Secondary joints inherit the animated parent and only need their bind transforms.
            if bone.name not in bind and bone.name not in accessories:
                continue
            rotation = bone.rotation_quaternion.copy()
            if bone.name in previous_rotation:
                rotation.make_compatible(previous_rotation[bone.name])
            bone.rotation_quaternion = rotation
            previous_rotation[bone.name] = rotation
            bone.keyframe_insert(data_path="location", frame=index + 1, group=bone.name)
            bone.keyframe_insert(data_path="rotation_quaternion", frame=index + 1, group=bone.name)
    for frame in sorted({1, len(source) // 2, len(source)}):
        scene.frame_set(frame)
        probe(meshes, rig, output / f"{name}-{frame:03}.json")
    export_fbx(rig, [], output / f"{name}.fbx", True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("avatar", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--rig-only", action="store_true", help="Update the mesh without rebaking the four motion clips")
    parser.add_argument("--reference", type=Path, default=Path(__file__).resolve().parents[1] / "Saved/VRMCompanion")
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    args.output.mkdir(parents=True, exist_ok=True)
    motion = args.reference / "Motion"
    key_data = json.loads((motion / "motion_manifest.json").read_text(encoding="utf-8"))
    walk = json.loads((motion / "walk.json").read_text(encoding="utf-8"))
    key_data["clips"]["NaturalWalk"] = {key: walk[key] for key in ("start_frame", "end_frame")}
    canonical = semantic_names(read_vrm(args.reference / "Victoria_Rubin.vrm")[0])
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.fps = key_data["fps"]
    bind = read_source_action(motion / "CompanionRig.fbx", None)
    sources = {}
    for name in (() if args.rig_only else CLIPS):
        key = key_data["clips"][name]
        sources[name] = read_source_action(motion / f"{name}.fbx", key["end_frame"] - key["start_frame"] + 1)
    rig, meshes, materials = import_avatar(args.avatar, args.output, canonical, bind, rig_only=args.rig_only)
    for bone in rig.pose.bones:
        bone.rotation_mode = "QUATERNION"
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    from BindCompanionDrape import bind_drape
    bind_drape(rig, meshes)
    export_fbx(rig, meshes, args.output / "CompanionRig.fbx", False)
    if args.rig_only:
        return
    for name in CLIPS:
        bake_clip(name, rig, meshes, bind, sources[name], args.output)
    manifest = {key: key_data[key] for key in ("fps", "clips", "seat_pivot")}
    manifest["materials"] = materials
    (args.output / "avatar_manifest.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    print(f"LOCAL_AVATAR_READY {args.output}")


if __name__ == "__main__":
    main()
