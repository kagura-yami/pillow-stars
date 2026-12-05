"""Author Victoria Rubin's skinned bed poses and FBX clips at 30 fps.

Run in Blender with --python BakeCompanionMotion.py -- <Victoria_Rubin.vrm> <output>.
The rig and clips share one bind pose. Hold SeatToBack's first sample for seated idle.
"""

import json
import struct
import sys
from math import radians, sqrt
from pathlib import Path

import bpy
from mathutils import Matrix, Quaternion, Vector


FPS = 30
BED_EDGE = .13
EXPORT_ROTATION = Matrix.Rotation(radians(-90), 4, "Z")
SIDES = (("left", -1), ("right", 1))


def load_avatar(source, output):
    data = source.read_bytes()
    magic, version, length, json_size, chunk = struct.unpack_from("<4s4I", data)
    if (magic, version, length, chunk) != (b"glTF", 2, len(data), 0x4E4F534A):
        raise ValueError("Expected a glTF 2 VRM container")
    document = json.loads(data[20:20 + json_size])
    vrm = document["extensions"]["VRM"]
    if vrm["meta"]["title"] != "Victoria Rubin" or vrm["meta"]["licenseName"] != "CC0":
        raise ValueError("Expected the Victoria Rubin VRM credited in Content/CompanionCredits")
    glb = output / "Victoria_Rubin.glb"
    glb.write_bytes(data)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(glb))
    meshes = [bpy.data.objects[node["name"]] for node in document["nodes"] if "mesh" in node and "skin" in node]
    rig = next(item for item in bpy.context.scene.objects if item.type == "ARMATURE")
    humanoid = {item["bone"]: document["nodes"][item["node"]]["name"] for item in vrm["humanoid"]["humanBones"]}
    for index, material in enumerate(document["materials"]):
        bpy.data.materials[material["name"]].name = f"Surface_{index:02}"

    blink = next(group for group in vrm["blendShapeMaster"]["blendShapeGroups"] if group["presetName"] == "blink")
    for mesh in meshes:
        if not mesh.data.shape_keys:
            continue
        node = next(node for node in document["nodes"] if node["name"] == mesh.name and "mesh" in node)
        keys = mesh.data.shape_keys.key_blocks
        basis = [vertex.co.copy() for vertex in keys[0].data]
        closed = [point.copy() for point in basis]
        bindings = [entry for entry in blink["binds"] if entry["mesh"] == node["mesh"]]
        for entry in bindings:
            for i, vertex in enumerate(keys[entry["index"] + 1].data):
                closed[i] += (vertex.co - basis[i]) * (entry["weight"] / 100.0)
        for shape in reversed(list(keys)):
            mesh.shape_key_remove(shape)
        if bindings:
            mesh.shape_key_add(name="Basis")
            lid = mesh.shape_key_add(name="Blink")
            for point, target in zip(lid.data, closed, strict=True):
                point.co = target

    for obj in bpy.context.scene.objects:
        if obj.type == "MESH" and obj not in meshes:
            obj.hide_render = True
    return rig, meshes, humanoid


def axis_angle(axis, degrees):
    return Quaternion(axis, radians(degrees))


def rotate_at_head(bone, rotation):
    joint = bone.head.copy()
    bone.matrix = Matrix.Translation(joint) @ rotation.to_matrix().to_4x4() @ Matrix.Translation(-joint) @ bone.matrix
    bpy.context.view_layer.update()


def aim(bone, child, direction):
    rotate_at_head(bone, (child.head - bone.head).normalized().rotation_difference(Vector(direction).normalized()))


def aim_arm(upper, forearm, wrist, target, pole):
    a = (forearm.head - upper.head).length
    b = (wrist.head - forearm.head).length
    reach = Vector(target) - upper.head
    direction = reach.normalized()
    distance = min(reach.length, a + b - .012)
    direction_to_elbow = Vector(pole) - direction * Vector(pole).dot(direction)
    along = (a * a - b * b + distance * distance) / (2 * distance)
    elbow = upper.head + direction * along + direction_to_elbow.normalized() * sqrt(max(0, a * a - along * along))
    aim(upper, forearm, elbow - upper.head)
    aim(forearm, wrist, upper.head + direction * distance - forearm.head)


def reset(rig):
    for bone in rig.pose.bones:
        bone.rotation_mode = "QUATERNION"
        bone.matrix_basis = Matrix.Identity(4)
    bpy.context.view_layer.update()


def pose_model(rig, humanoid, name):
    reset(rig)
    bones = rig.pose.bones

    def human(part):
        return bones[humanoid[part]]

    torso_pitch = {"seat": -4, "brace": 4, "tuck": -10, "back": -5, "curl": -5, "side": -4, "turn": 1, "prone": 8}[name]
    rotate_at_head(human("chest"), axis_angle((1, 0, 0), torso_pitch))
    head_turn = {"seat": 0, "brace": -7, "tuck": -16, "back": -12, "curl": -8, "side": 10, "turn": 29, "prone": 62}[name]
    rotate_at_head(human("head"), axis_angle((0, 0, 1), head_turn))
    head_pitch = {"seat": 2, "brace": -6, "tuck": -9, "back": -8, "curl": -4, "side": -6, "turn": -5, "prone": -8}[name]
    rotate_at_head(human("neck"), axis_angle((1, 0, 0), head_pitch))

    for label, side in SIDES:
        thigh, shin, foot, toe = (human(label + part) for part in ("UpperLeg", "LowerLeg", "Foot", "Toes"))
        if name in ("seat", "brace"):
            upper_leg = (side * .09, 1.0, -.055)
            lower_leg = (-side * .035, -.13, -1)
            shoe = (side * .10, 1, -.42)
            if name == "brace":
                upper_leg = (side * .13, 1, .10)
                lower_leg = (-side * .03, -.20, -1)
        else:
            leg_angles = {
                "tuck": (1.3 + side * .08, .27, .11), "back": (.25 + side * .035, -.315, .12),
                "curl": (.57 + side * .14, -.67 - side * .19, .12),
                "side": (.56 + side * .11, -.67 - side * .24, .10),
                "turn": (.25 + side * .16, -.37 - side * .22, .13),
                "prone": (.015 + side * .035, .13 + side * .03, .14),
            }
            bend, drop, spread = leg_angles[name]
            upper_leg = (side * spread, bend, -1)
            lower_leg = (-side * .065, drop, -1)
            shoe = (side * .20, .63, -.78) if name != "prone" else (side * .19, .32, -.96)
            if name in ("side", "turn"):
                upper_leg = (-.08 - side * .18, bend, -1)
                lower_leg = (-.03 - side * .125, drop, -1)
        aim(thigh, shin, upper_leg)
        aim(shin, foot, lower_leg)
        aim(foot, toe, shoe)

        upper, forearm, wrist, fingers = (human(label + part) for part in
                                          ("UpperArm", "LowerArm", "Hand", "MiddleProximal"))
        arm_targets = {
            "seat": ((side * .151, .235, 1.055), (side * .9, -.38, -.36), (-side * .45, .96, -.18)),
            "brace": ((side * .249, -.17, .965), (side, -.14, .04), (side * .18, -.78, -.46)),
            "tuck": ((side * .217, -.19, 1.008), (side, -.47, .32), (side * .1, -.22, -.90)),
            "back": ((side * .229, -.03, 1.018 + side * .045), (side, -.28, .18), (side * .12, -.05, -1)),
            "curl": ((side * .154, .165, 1.28 + side * .06), (side, .16, -.28), (-side * .25, .33, .94)),
            "side": ((-.08 - side * .035, .205 + side * .023, 1.40 - side * .078), (-.64, .96, -.46),
                     (-side * .15, .29, .94)),
            "turn": ((side * .142, .16 + side * .022, 1.36 - side * .036), (-.37, .94, -.22),
                     (-side * .18, .13, .96)),
            "prone": ((side * .158, .067 - side * .017, 1.43 - side * .068), (side, .60, -.19),
                      (-side * .58, .08, .878)),
        }
        target, pole, hand_direction = arm_targets[name]
        aim_arm(upper, forearm, wrist, target, pole)
        aim(wrist, fingers, hand_direction)

    skirt_angles = {
        "seat": (81, 30, -48), "brace": (83, 32, -40), "tuck": (51, 30, 22),
        "back": (12, 8, 30), "curl": (28, 15, 26), "side": (24, 13, 18),
        "turn": (10, 8, 15), "prone": (-21, -4, 9),
    }
    # The skirt bone roots are children of the thighs. Set their bases in the hips' frame
    # so the thigh rotations do not throw the back hem upward or pull the waist apart.
    for side in ("L", "R"):
        for region, angle in zip(("Front", "Side", "Back"), skirt_angles[name], strict=True):
            bone = bones[f"J_Sec_{side}_Skirt{region}0"]
            anchor = bone.bone.head_local
            correction = Vector((.064 if side == "L" and name in ("side", "turn") else 0, 0, 0))
            bone.matrix = (Matrix.Translation(anchor + correction) @ Matrix.Rotation(radians(angle), 4, "X")
                           @ Matrix.Translation(-anchor) @ bone.bone.matrix_local)
            bpy.context.view_layer.update()
    return {bone.name: bone.matrix_basis.decompose() for bone in bones}


def mix_pose(rig, start_pose, end_pose, alpha):
    for bone in rig.pose.bones:
        location, rotation, scale = start_pose[bone.name]
        target_location, target_rotation, target_scale = end_pose[bone.name]
        bone.location = location.lerp(target_location, alpha)
        bone.rotation_quaternion = rotation.slerp(target_rotation, alpha)
        bone.scale = scale.lerp(target_scale, alpha)
    bpy.context.view_layer.update()


def export_fbx(rig, meshes, filename, animate):
    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    for mesh in meshes:
        mesh.select_set(True)
    bpy.context.view_layer.objects.active = rig
    rig.matrix_world = EXPORT_ROTATION
    bpy.context.view_layer.update()
    bpy.ops.export_scene.fbx(filepath=str(filename), use_selection=True, object_types={"ARMATURE", "MESH"},
                             axis_forward="-Y", axis_up="Z", add_leaf_bones=False, mesh_smooth_type="FACE",
                             bake_anim=animate, bake_anim_use_nla_strips=False, bake_anim_use_all_actions=False,
                             bake_anim_force_startend_keying=True, bake_anim_step=1, bake_anim_simplify_factor=0)
    rig.matrix_world = Matrix.Identity(4)
    bpy.context.view_layer.update()


def configure_presentation(rig, humanoid, tilt, roll, forward):
    root = rig.pose.bones["Root"]
    hips = rig.pose.bones[humanoid["hips"]]
    pivot = hips.head.copy()
    transform = Matrix.Rotation(radians(roll), 4, "Y") @ Matrix.Rotation(radians(tilt), 4, "X")
    root.matrix = Matrix.Translation(Vector((0, forward, 0))) @ transform @ Matrix.Translation(-pivot) @ root.matrix
    bpy.context.view_layer.update()


def mattress_contact(rig, body, support_indices, tilt):
    graph = bpy.context.evaluated_depsgraph_get()
    positions = body.evaluated_get(graph).data.vertices
    # The body, heels and undergarment drive support. Loose cloth and hair are posed independently.
    # Keep feet outside the front edge free while the pelvis and hands transfer onto the bed.
    max_forward = BED_EDGE + 1.10 * min(1, max(0, (tilt - 15) / 48))
    candidates = [positions[index].co.z + max(0, positions[index].co.y - max_forward) * 4.1
                  for index in support_indices]
    root = rig.pose.bones["Root"]
    root.matrix = Matrix.Translation(Vector((0, 0, .012 - min(candidates)))) @ root.matrix
    bpy.context.view_layer.update()


def settle_feet(rig, humanoid, body, shoe_indices, tilt, roll):
    weight = min(1, max(0, (tilt - 68) / 17))
    if weight == 0:
        return
    graph = bpy.context.evaluated_depsgraph_get()
    vertices = body.evaluated_get(graph).data.vertices
    soles = {label: min(vertices[index].co.z for index in indices) for label, indices in shoe_indices.items()}
    around_side = max(0.0, 1.0 - abs(roll + 90) / 70)
    for label, side in SIDES:
        thigh, shin, foot = (rig.pose.bones[humanoid[label + part]] for part in ("UpperLeg", "LowerLeg", "Foot"))
        lift = .039 + (.043 * around_side if side == 1 else 0)
        shift = (lift - soles[label]) * weight
        if abs(shift) < .005:
            continue
        orientation = foot.matrix.copy()
        pole = shin.head - thigh.head
        aim_arm(thigh, shin, foot, foot.head + Vector((0, 0, shift)), pole)
        orientation.translation = foot.head
        foot.matrix = orientation
        bpy.context.view_layer.update()


def probe_pose(rig, meshes, humanoid, frame, clip):
    graph = bpy.context.evaluated_depsgraph_get()
    points = [vertex.co for mesh in meshes for vertex in mesh.evaluated_get(graph).data.vertices]
    bounds = [[round(op(point[axis] for point in points), 4) for op in (min, max)] for axis in (1, 0, 2)]
    probes = {}
    for part in ("hips", "chest", "head", "leftLowerArm", "rightLowerArm", "leftHand", "rightHand",
                 "leftLowerLeg", "rightLowerLeg", "leftFoot", "rightFoot"):
        joint = rig.pose.bones[humanoid[part]].head
        probes[part] = [round(joint[axis], 4) for axis in (1, 0, 2)]
    return {"clip": clip, "frame": frame, "forward_lateral_height_m": bounds, "joint_positions_m": probes}


def bounds_cm(bounds):
    return {"min": [round(axis[0] * 100, 2) for axis in bounds],
            "max": [round(axis[1] * 100, 2) for axis in bounds]}


def render_preview(output, name, seated, reverse=False):
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x = 720
    scene.render.resolution_y = 560
    scene.render.resolution_percentage = 100
    if not scene.world:
        scene.world = bpy.data.worlds.new("Preview")
    scene.world.color = (.075, .075, .075)
    camera = bpy.data.objects.new("Preview Camera", bpy.data.cameras.new("Preview Camera"))
    camera.location = (2.7, 1.32, 1.26) if seated else ((-2.5 if reverse else 2.5), 1.04, 1.35)
    target = Vector((0, -.07, .17 if seated else .28))
    camera.rotation_euler = (target - camera.location).to_track_quat("-Z", "Y").to_euler()
    camera.data.type = "ORTHO"
    camera.data.ortho_scale = 2.22 if seated else 2.37
    scene.collection.objects.link(camera)
    scene.camera = camera
    light = bpy.data.objects.new("Preview Key", bpy.data.lights.new("Preview Key", "AREA"))
    light.data.energy, light.data.size = 300, 3
    light.location = (-1.3, 1.8, 2.6)
    light.rotation_euler = (-light.location).to_track_quat("-Z", "Y").to_euler()
    scene.collection.objects.link(light)

    def surface(name, color):
        material = bpy.data.materials.get(name) or bpy.data.materials.new(name)
        material.use_nodes = True
        shader = material.node_tree.nodes.get("Principled BSDF")
        shader.inputs["Base Color"].default_value = (*color, 1)
        shader.inputs["Roughness"].default_value = .86
        return material

    bed_length = 1.28 if seated else 2.0
    bed_center = BED_EDGE - bed_length * .5 if seated else 0
    bpy.ops.mesh.primitive_cube_add(size=1, location=(0, bed_center, -.06))
    bed = bpy.context.object
    bed.dimensions = (1.02, bed_length, .12)
    bed.data.materials.append(surface("Preview Mattress", (.04, .06, .085)))
    pillow = None
    if not seated:
        bpy.ops.mesh.primitive_uv_sphere_add(segments=32, ring_count=16, location=(0, -.735, .03))
        pillow = bpy.context.object
        pillow.dimensions = (.63, .44, .105)
        pillow.data.materials.append(surface("Preview Pillow", (.12, .17, .23)))
    scene.render.filepath = str(output / f"{name}.png")
    bpy.ops.render.render(write_still=True)
    for obj in (camera, light, bed, pillow):
        if obj:
            bpy.data.objects.remove(obj, do_unlink=True)


def write_clip(name, keyposes, poses, rig, meshes, humanoid, body, support_indices, shoe_indices, output):
    scene = bpy.context.scene
    scene.frame_start, scene.frame_end = 1, keyposes[-1][0]
    rig.animation_data_clear()
    properties = ("location", "rotation_quaternion", "scale")
    readings = []
    for frame in range(1, scene.frame_end + 1):
        scene.frame_set(frame)
        start, end = next((a, b) for a, b in zip(keyposes, keyposes[1:]) if frame <= b[0])
        alpha = (frame - start[0]) / (end[0] - start[0])
        eased = alpha * alpha * (3.0 - 2.0 * alpha)
        mix_pose(rig, poses[start[1]], poses[end[1]], eased)
        tilt, roll, shift = (a * (1 - eased) + b * eased for a, b in zip(start[2:], end[2:], strict=True))
        configure_presentation(rig, humanoid, tilt, roll, shift)
        mattress_contact(rig, body, support_indices, tilt)
        settle_feet(rig, humanoid, body, shoe_indices, tilt, roll)
        for bone in rig.pose.bones:
            for prop in properties:
                bone.keyframe_insert(prop, frame=frame, group=bone.name)
        if frame in {key[0] for key in keyposes}:
            readings.append(probe_pose(rig, meshes, humanoid, frame, name))
    rig.animation_data.action.name = name
    export_fbx(rig, [], output / f"{name}.fbx", True)
    for frame, _, tilt, roll, _ in keyposes:
        scene.frame_set(frame)
        for mesh in meshes:
            if mesh.data.shape_keys:
                mesh.data.shape_keys.key_blocks["Blink"].value = 1 if name != "SeatToBack" or frame >= 79 else 0
        render_preview(output, f"{name}_{frame:03}", tilt < 29, -133 < roll < -55)
    for mesh in meshes:
        if mesh.data.shape_keys:
            mesh.data.shape_keys.key_blocks["Blink"].value = 0
    return readings


def main():
    source, output = (Path(value).resolve() for value in sys.argv[sys.argv.index("--") + 1:])
    output.mkdir(parents=True, exist_ok=True)
    rig, meshes, humanoid = load_avatar(source, output)
    scene = bpy.context.scene
    scene.render.fps = FPS
    body = next(mesh for mesh in meshes if mesh.name == "Body")
    support_indices = {i for face in body.data.polygons if face.material_index in (0, 2) for i in face.vertices}
    shoes = {i for face in body.data.polygons if face.material_index == 2 for i in face.vertices}
    shoe_indices = {"left": {i for i in shoes if body.data.vertices[i].co.x < 0}}
    shoe_indices["right"] = shoes - shoe_indices["left"]
    reset(rig)
    rig_bounds = bounds_cm(probe_pose(rig, meshes, humanoid, 1, "Bind")["forward_lateral_height_m"])
    export_fbx(rig, meshes, output / "CompanionRig.fbx", False)
    poses = {name: pose_model(rig, humanoid, name) for name in
             ("seat", "brace", "tuck", "back", "curl", "side", "turn", "prone")}
    clips = {
        "SeatToBack": [(1, "seat", 0, 0, 0), (17, "brace", 16, -7, -.12), (42, "tuck", 55, -12, -.14),
                       (79, "back", 87, -3, -.153), (109, "back", 90, 0, -.145)],
        "BackToSide": [(1, "back", 90, 0, -.145), (25, "curl", 90, -22, -.145),
                       (55, "side", 90, -81, -.145), (79, "side", 90, -88, -.145)],
        "SideToProne": [(1, "side", 90, -88, -.145), (27, "turn", 90, -118, -.145),
                        (61, "prone", 90, -173, -.145), (88, "prone", 90, -180, -.145)],
    }
    readings = []
    for name, keyposes in clips.items():
        readings.extend(write_clip(name, keyposes, poses, rig, meshes, humanoid, body, support_indices, shoe_indices, output))
    (output / "motion.json").write_text(json.dumps({"fps": FPS, "samples": readings}, indent=2), encoding="utf-8")
    endpoints = {"Seated": ("SeatToBack", 1), "Back": ("SeatToBack", 109),
                 "Side": ("BackToSide", 79), "Prone": ("SideToProne", 88)}
    manifest = {"fps": FPS, "rig_bounds_cm": rig_bounds,
                "clips": {name: {"start_frame": keys[0][0], "end_frame": keys[-1][0]} for name, keys in clips.items()},
                "pose_bounds_cm": {pose: bounds_cm(next(row["forward_lateral_height_m"] for row in readings
                                                        if (row["clip"], row["frame"]) == endpoint))
                                   for pose, endpoint in endpoints.items()}}
    (output / "motion_manifest.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")


if __name__ == "__main__":
    main()
