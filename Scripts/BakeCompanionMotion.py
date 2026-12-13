"""Author Victoria Rubin's skinned bed poses and FBX clips at 30 fps.

Run in Blender with --python BakeCompanionMotion.py -- <Victoria_Rubin.vrm> <output>.
The rig and clips share one bind pose. Hold SeatToBack's first sample for seated idle.
"""

import argparse
from bisect import bisect_right
import json
import struct
import sys
from math import exp, radians, sqrt
from pathlib import Path

import bpy
from mathutils import Matrix, Quaternion, Vector


FPS = 30
BED_EDGE = .13
# Reference bed in the seated character's Blender axes (lateral, forward, up).
SEAT_TO_MATTRESS = Vector((-.065, -.585, 0.0))
# This is the center of the quarter-turn from the seated origin to SEAT_TO_MATTRESS.
SEAT_PIVOT = Vector((-.325, -.260, 0.0))
EXPORT_ROTATION = Matrix.Rotation(radians(-90), 4, "Z")
SIDES = (("left", -1), ("right", 1))
# Render frames at 30 Hz for the existing action beats. The largest weight shifts get the most time.
CLIP_BEAT_FRAMES = {
    "SeatToBack": (1, 24, 43, 69, 104, 136, 157),
    "BackToSide": (1, 27, 56, 90, 110),
    "SideToProne": (1, 21, 53, 86, 110),
}


def stylize_face(expression, positions, basis, iris, highlights):
    """Finish Victoria's comic reactions in bind space, before FBX axis conversion."""
    if expression == "CompanionBlank":
        # The sclera is a separate skinned shell. Tuck both moving layers behind it,
        # including enough clearance for eye tracking to rotate the hidden iris.
        for i in iris | highlights:
            positions[i].y -= .033
        # Round the two eye openings. Use a continuous field on both sides of
        # the seam so that the skin, white of the eye and liner stay connected.
        for point, (x, y, z) in zip(positions, basis, strict=True):
            if y > .035:
                dx = abs(x) - .045
                dz = z - 1.556
                falloff = exp(-(dx / .040) ** 4 - (dz / .029) ** 4)
                point.x -= (.27 if x > 0 else -.27) * dx * falloff
                point.y += .115 * dx * falloff
                point.z -= .15 * dz * falloff
    elif expression in ("CompanionHeart", "CompanionCat", "CompanionDizzy"):
        # Both layers are skinned to the eye. Warp them as a pair, following
        # the slant of the original eye surface when changing the contour.
        for i in iris | highlights:
            x, y, z = basis[i]
            u = (abs(x) - .043) / .015
            v = (z - 1.558) / .020
            if expression == "CompanionHeart":
                # Round the upper lobes, pinch the notch and taper to a point.
                width = 1.04 + .23 * v
                height = v * (1.25 - .87 * exp(-(u / .32) ** 2)) if v > 0 else v * (1.17 - .59 * abs(u))
                dx = .015 * u * width
                dz = .012 * height
            elif expression == "CompanionCat":
                dx = .009 * u * (1 - .48 * abs(v))
                dz = .021 * v
            else:
                # Tiny off-balance pupils, tucked inside the wide-open lids.
                dx = .006 * u - .002
                dz = .007 * v + (.003 if x > 0 else -.003)
            new_x = .044 + dx
            positions[i] = Vector((new_x if x > 0 else -new_x, y + .42 * (abs(x) - new_x), 1.557 + dz))
    elif expression in ("CompanionOwo", "CompanionSparkle", "CompanionTear"):
        # Preserve eye size when raising the lids. The original surprised key
        # shrinks the irises, which reads as alarm rather than anticipation.
        for i in iris | highlights:
            positions[i] = basis[i].copy()
            if i in highlights and expression != "CompanionOwo":
                point = positions[i]
                upper = min(1, max(0, (point.z - 1.553) / .009))
                offset = point.x - (.043 if point.x > 0 else -.043)
                point.x += upper * (.56 * offset - .006)
                point.z += upper * (.40 * (point.z - 1.558) - .003)
                point.y += upper * .0007 - .42 * (abs(point.x) - abs(basis[i].x))

    for point, (x, y, z) in zip(positions, basis, strict=True):
        if y < .018 or not 1.477 < z < 1.531:
            continue
        lip = exp(-((x - .00048) / .022) ** 2 - ((z - 1.503) / .009) ** 2)
        if expression in ("CompanionExcited", "CompanionOwo", "CompanionCat"):
            # Raise the center of the small smile into the doubled curve of a w.
            if 1.487 < z < 1.519:
                height = .005 if expression == "CompanionExcited" else .009
                point.z += height * exp(-((x - .00048) / .0064) ** 2 - ((z - 1.503) / .0062) ** 2)
                if expression == "CompanionOwo":
                    point.x -= .22 * (x - .00048) * lip
        elif expression == "CompanionPuff":
            cheek = exp(-((abs(x) - .054) / .023) ** 2 - ((z - 1.506) / .015) ** 2)
            point.x += (.008 if x > 0 else -.008) * cheek
            point.y += .007 * cheek + .003 * lip
        elif expression == "CompanionDizzy":
            point.z += .0045 * lip * ((x / .005) ** 2 - 1) * exp(-(x / .009) ** 2)
        elif expression == "CompanionSmug":
            point.z += .28 * x * lip
        elif expression in ("CompanionSqueeze", "CompanionBlank"):
            # Narrow both the lip contour and mouth cavity, including teeth.
            point.x = .00048 + (point.x - .00048) * (1 - .64 * exp(-((x - .00048) / .028) ** 4))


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

    groups = vrm["blendShapeMaster"]["blendShapeGroups"]
    by_preset = {group["presetName"]: group for group in groups}
    extra_eyes = next(group for group in groups if group["name"] == "Extra")["binds"]
    face_index = extra_eyes[0]["mesh"]
    target_names = document["meshes"][face_index]["primitives"][0]["extras"]["targetNames"]
    happy_shapes = {"BRW_Joy": .25, "MTH_Fun": .86, "MTH_U": .14}
    def facial_parts(**parts):
        return [
            {"mesh": face_index, "index": next(i for i, name in enumerate(target_names) if name.endswith("_" + shape)),
             "weight": weight * 100.0}
            for shape, weight in parts.items()
        ]

    # Keep the mouth, lids and brows independent. ALL_Fun/ALL_Joy include
    # eyelids and a mouth, so mixing the full expressions with blinks distorts the face.
    expressions = {
        "Blink": by_preset["blink"]["binds"],
        "CompanionSmile": facial_parts(MTH_Fun=1.0),
        "CompanionExcited": extra_eyes + facial_parts(**happy_shapes),
        "CompanionMouthA": by_preset["a"]["binds"],
        "CompanionMouthO": by_preset["o"]["binds"],
        "CompanionJoy": facial_parts(EYE_Joy=1.0, BRW_Joy=.55),
        "CompanionRelax": facial_parts(EYE_Close=.45, BRW_Fun=.26),
        "CompanionBrow": facial_parts(BRW_Surprised=1.0),
        # Each reaction owns the whole face. No additional blink, vowel or
        # smile should be mixed over these targets at full weight.
        "CompanionSqueeze": extra_eyes + facial_parts(BRW_Sorrow=.56, MTH_U=.52, MTH_Angry=.36),
        "CompanionOwo": facial_parts(EYE_Surprised=1, BRW_Surprised=.70, MTH_Fun=.92, MTH_U=.08),
        "CompanionBlank": facial_parts(EYE_Surprised=1, BRW_Surprised=1, MTH_O=.40),
        "CompanionWink": facial_parts(EYE_Joy_L=1, BRW_Joy=.60, MTH_Fun=.40, MTH_Joy=.60),
        "CompanionPuff": facial_parts(EYE_Angry=.46, BRW_Angry=.64, MTH_Angry=.75, MTH_Sorrow=.25),
        "CompanionShy": facial_parts(EYE_Sorrow=.52, EYE_Close=.24, BRW_Sorrow=.61, MTH_Fun=.54),
        "CompanionSparkle": facial_parts(EYE_Surprised=.86, BRW_Joy=.70, MTH_Joy=.73, MTH_Fun=.27),
        "CompanionTear": facial_parts(EYE_Sorrow=.94, BRW_Sorrow=1, MTH_Sorrow=.86),
        "CompanionTease": facial_parts(EYE_Joy_R=1, BRW_Fun=.65, MTH_Joy=.74, HA_Fung1=.90),
        "CompanionSmug": facial_parts(EYE_Close=.38, EYE_Angry=.24, BRW_Fun=.84, MTH_Fun=.94),
        "CompanionHeart": facial_parts(EYE_Surprised=.86, BRW_Joy=.85, MTH_Fun=.66, MTH_Joy=.34),
        "CompanionCat": facial_parts(EYE_Angry=.53, BRW_Fun=.56, MTH_Fun=.98, MTH_U=.02),
        "CompanionDizzy": facial_parts(EYE_Surprised=.92, BRW_Sorrow=.86, MTH_Angry=.50, MTH_O=.15),
        "CompanionSweat": facial_parts(EYE_Joy=.95, BRW_Sorrow=1, MTH_I=.42, MTH_Fun=.36),
    }
    for mesh in meshes:
        if not mesh.data.shape_keys:
            continue
        node = next(node for node in document["nodes"] if node["name"] == mesh.name and "mesh" in node)
        keys = mesh.data.shape_keys.key_blocks
        basis = [vertex.co.copy() for vertex in keys[0].data]
        targets = {}
        if node["mesh"] == face_index:
            def vertices_for(material):
                slot = next(i for i, item in enumerate(document["materials"]) if material in item["name"])
                return {v for poly in mesh.data.polygons if mesh.data.materials[poly.material_index].name
                        == f"Surface_{slot:02}" for v in poly.vertices}
            iris = vertices_for("_EyeIris_")
            highlights = vertices_for("_EyeHighlight_")
            if not iris or not highlights:
                raise ValueError("Victoria is missing the eye layers used for comic reactions")
        for expression, entries in expressions.items():
            bindings = [entry for entry in entries if entry["mesh"] == node["mesh"]]
            if not bindings:
                continue
            positions = [point.copy() for point in basis]
            for entry in bindings:
                for i, vertex in enumerate(keys[entry["index"] + 1].data):
                    positions[i] += (vertex.co - basis[i]) * (entry["weight"] / 100.0)
            if node["mesh"] == face_index:
                stylize_face(expression, positions, basis, iris, highlights)
            targets[expression] = positions
        for shape in reversed(list(keys)):
            mesh.shape_key_remove(shape)
        if targets:
            mesh.shape_key_add(name="Basis")
            for expression, positions in targets.items():
                shape = mesh.shape_key_add(name=expression, from_mix=False)
                shape.value = 0.0  # Blender 5.0 otherwise starts a new key fully engaged.
                for point, target in zip(shape.data, positions, strict=True):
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


def aim_arm(upper, forearm, wrist, target, pole, elbow_floor=None, reach_slack=.012):
    a = (forearm.head - upper.head).length
    b = (wrist.head - forearm.head).length
    reach = Vector(target) - upper.head
    direction = reach.normalized()
    distance = max(abs(a - b) + .0001, min(reach.length, a + b - reach_slack))
    direction_to_elbow = (Vector(pole) - direction * Vector(pole).dot(direction)).normalized()
    along = (a * a - b * b + distance * distance) / (2 * distance)
    center = upper.head + direction * along
    radius = sqrt(max(0, a * a - along * along))
    if elbow_floor is not None and center.z + direction_to_elbow.z * radius < elbow_floor:
        up = Vector((0, 0, 1)) - direction * direction.z
        if radius * up.length > .0001:
            # Keep the original side of the elbow circle while raising it to the surface.
            vertical = max(-1.0, min(1.0, (elbow_floor - center.z) / (radius * up.length)))
            up.normalize()
            across = direction.cross(up)
            side = 1 if direction_to_elbow.dot(across) >= 0 else -1
            direction_to_elbow = vertical * up + side * sqrt(max(0, 1 - vertical * vertical)) * across
    elbow = center + direction_to_elbow * radius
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


def pose_roll(rig, humanoid, name):
    # The hip roll is applied separately in mattress space. These poses control
    # which joints lead it and which limbs are carrying weight.
    base, twist, legs = {
        "gather": ("back", -6, ((-.095, .27, -.35), (.12, .79, -1.00))),
        "drive": ("curl", -15, ((-.11, .32, -.46), (.14, .73, -1.03))),
        "side": ("side", -2, ((-.19, .40, -.57), (-.23, .64, -.81))),
        "reach": ("side", -9, ((-.16, .39, -.59), (-.25, .70, -.87))),
        "turn": ("turn", -16, ((-.12, .21, -.35), (-.14, .56, -.82))),
        "lower": ("prone", -7, ((-.12, .03, -.08), (.14, .24, -.31))),
        "prone": ("prone", 0, ((-.14, .02, .07), (.16, .04, .08))),
    }[name]
    pose_model(rig, humanoid, base)
    bones = rig.pose.bones
    rotate_at_head(bones[humanoid["spine"]], axis_angle((0, 0, 1), twist))

    for (label, side), (spread, bend, drop) in zip(SIDES, legs, strict=True):
        thigh, shin, foot, toes = (bones[humanoid[label + part]] for part in ("UpperLeg", "LowerLeg", "Foot", "Toes"))
        aim(thigh, shin, (spread, bend, -1))
        aim(shin, foot, (-side * .055, drop, -1))
        planted = label == "right" and name in ("gather", "drive")
        aim(foot, toes, (side * .10, .09 if planted else .32, -.96))

        upper, forearm, wrist, fingers = (bones[humanoid[label + part]] for part in
                                          ("UpperArm", "LowerArm", "Hand", "MiddleProximal"))
        if name == "drive":
            # The free arm follows the chest, with the elbow soft and hand low.
            target = (-.20, .08, 1.14) if side < 0 else (-.065, .055, 1.20)
            pole = (-.85, .20, -.38) if side < 0 else (.32, -.67, -.35)
            aim_arm(upper, forearm, wrist, target, pole)
            aim(wrist, fingers, (-side * .18, .28, .94))
        elif name in ("reach", "turn") and side > 0:
            aim_arm(upper, forearm, wrist, (.02, .23, 1.24), (.86, .64, -.35))
            aim(wrist, fingers, (-.22, .10, .97))
        elif name in ("lower", "prone"):
            aim_arm(upper, forearm, wrist, (side * .16, .075, 1.43 + side * .025), (side, .86, -.52))
            aim(wrist, fingers, (-side * .38, .03, .93))

    return {bone.name: bone.matrix_basis.decompose() for bone in bones}


class MotionCurve:
    """Shape-preserving cubic Hermite interpolation through authored samples."""

    def __init__(self, frames, values, settle_ends=True):
        self.values = tuple(values)
        spans = [b - a for a, b in zip(frames, frames[1:])]
        rates = [(b - a) / span for a, b, span in zip(self.values, self.values[1:], spans)]
        slopes = [0.0 if settle_ends else rates[0]]
        for a, b, left, right in zip(rates, rates[1:], spans, spans[1:]):
            w1, w2 = 2 * right + left, right + 2 * left
            slopes.append((w1 + w2) / (w1 / a + w2 / b) if a * b > 0 else 0.0)
        slopes.append(0.0 if settle_ends else rates[-1])
        self.slopes = slopes

    def sample(self, span, weights):
        a, b, c, d = weights
        return a * self.values[span] + b * self.slopes[span] + c * self.values[span + 1] + d * self.slopes[span + 1]


def curve_sample(frames, frame):
    span = min(len(frames) - 2, bisect_right(frames, frame) - 1)
    width = frames[span + 1] - frames[span]
    t = min(1.0, max(0.0, (frame - frames[span]) / width))
    squared, cubed = t * t, t * t * t
    return span, (2 * cubed - 3 * squared + 1, (cubed - 2 * squared + t) * width,
                  -2 * cubed + 3 * squared, (cubed - squared) * width)


def bone_curves(frames, samples):
    # Keep successive equivalent quaternions in the same hemisphere before interpolating.
    rows = []
    previous = None
    for location, rotation, scale in samples:
        if previous is not None and rotation.dot(previous) < 0.0:
            rotation = -rotation
        rows.append((*location, *rotation, *scale))
        previous = rotation
    return tuple(MotionCurve(frames, axis) for axis in zip(*rows, strict=True))


def sample_pose(tracks, sample):
    for bone, channels in tracks:
        values = [channel.sample(*sample) for channel in channels]
        bone.location = values[:3]
        bone.rotation_quaternion = Quaternion(values[3:7]).normalized()
        bone.scale = values[7:]
    bpy.context.view_layer.update()


def pose_seat_transfer(rig, humanoid, name):
    pose_model(rig, humanoid, "brace" if name in ("reach", "plant") else "tuck")
    bones = rig.pose.bones
    chest = bones[humanoid["chest"]]
    neck = bones[humanoid["neck"]]
    chest_twist, head_look = {"reach": (16, 24), "plant": (12, 17), "swing": (9, 10), "lower": (4, 4)}[name]
    rotate_at_head(chest, axis_angle((0, 0, 1), chest_twist))
    lean = {"reach": -7, "plant": -15, "swing": -17, "lower": -11}[name]
    rotate_at_head(chest, axis_angle((0, 1, 0), lean))
    rotate_at_head(neck, axis_angle((0, 0, 1), head_look))
    # Bring the right knee up first, with the left foot hanging until the seat has moved inward.
    leg_directions = {
        "reach": (((-.08, 1, -.14), (.03, -.19, -1)), ((.14, 1, .10), (-.04, -.30, -1))),
        "plant": (((-.11, 1, -.06), (.04, -.24, -1)), ((.14, 1, .20), (-.03, -.37, -1))),
        "swing": (((-.15, 1, .18), (.08, -.31, -1)), ((.22, 1, .19), (-.09, -.53, -1))),
        "lower": (((-.10, .96, -1), (.05, -.18, -1)), ((.15, .47, -1), (-.06, -.43, -1))),
    }
    for (label, _), (thigh_direction, shin_direction) in zip(SIDES, leg_directions[name], strict=True):
        thigh, shin, foot = (bones[humanoid[label + part]] for part in ("UpperLeg", "LowerLeg", "Foot"))
        aim(thigh, shin, thigh_direction)
        aim(shin, foot, shin_direction)
    if name in ("reach", "plant"):
        # The free hand stays near the thigh until it is needed for the second support.
        upper, forearm, wrist, fingers = (bones[humanoid["right" + part]] for part in
                                          ("UpperArm", "LowerArm", "Hand", "MiddleProximal"))
        target = (.151, .232, 1.055) if name == "reach" else (.170, .172, 1.050)
        aim_arm(upper, forearm, wrist, target, (.9, -.38, -.36))
        aim(wrist, fingers, (-.45, .96, -.18))
    return {bone.name: bone.matrix_basis.decompose() for bone in bones}


def smooth_step(start, end, value):
    t = min(1.0, max(0.0, (value - start) / (end - start)))
    return t * t * (3.0 - 2.0 * t)


def travel_progress(start, stop, time):
    # Integrate eased acceleration into a steady traverse with gentle braking.
    edge = .23
    x = min(1.0, max(0.0, (time - start) / (stop - start)))
    if x > 1 - edge:
        return 1 - travel_progress(0.0, 1.0, 1 - x)
    if x < edge:
        y = x / edge
        return edge * (y ** 3 - .5 * y ** 4) / (1 - edge)
    return (x - edge / 2) / (1 - edge)


def seat_progress(frame, last_frame):
    time = (frame - 1) / (last_frame - 1)
    return travel_progress(.25, .68, time)


def seat_world_transform(frame, last_frame):
    rotation = axis_angle((0, 0, 1), -90 * seat_progress(frame, last_frame))
    return SEAT_PIVOT - rotation @ SEAT_PIVOT, rotation


def settle_seat_body(rig, body, indices, frame, frame_count, baseline_lift, initial_clearance):
    offset, rotation = seat_world_transform(frame, frame_count)
    points = body.evaluated_get(bpy.context.evaluated_depsgraph_get()).data.vertices
    samples = (offset + rotation @ points[index].co for index in indices)
    support = min(point.z + max(0.0, point.y - BED_EDGE) * 2.4 for point in samples)
    if initial_clearance is None:
        initial_clearance = support + baseline_lift
    seat_clearance = .009 + (initial_clearance - .009) * (1 - smooth_step(1, 18, frame))
    # Lift the loaded hip clear of the edge during the sweep, then put its weight back on the bed.
    seat_clearance += .058 * smooth_step(23, 38, frame) * (1 - smooth_step(62, 77, frame))
    final_blend = smooth_step(83, 104, frame)
    lift = (seat_clearance - support) * (1 - final_blend) + baseline_lift * final_blend
    # The pelvis and back can support the body. A dangling shoe or moving sleeve must not lift it.
    root = rig.pose.bones["Root"]
    root.matrix = Matrix.Translation(Vector((0, 0, lift))) @ root.matrix
    bpy.context.view_layer.update()
    return initial_clearance


def plant_seat_hands(rig, humanoid, frame, frame_count):
    offset, rotation = seat_world_transform(frame, frame_count)
    to_rig = rotation.inverted()
    bones = rig.pose.bones
    active = smooth_step(5, 19, frame) * (1 - smooth_step(88, 105, frame))
    if active <= 0:
        return
    palm_direction = Vector((-.78, -.63, 0)).normalized()
    pivot_wrist = SEAT_PIVOT - palm_direction * .018 + Vector((0, 0, .029))
    contacts = (
        ("left", (9, 25, 75, 87), pivot_wrist, palm_direction),
        ("right", (49, 68, 80, 96), (-.285, -.649, .032), (-.94, -.34, 0)),
    )
    for label, (reach, plant, release, rest), point, direction in contacts:
        weight = smooth_step(reach, plant, frame) * (1 - smooth_step(release, rest, frame))
        upper, forearm, wrist, middle, index, little = (
            bones[humanoid[label + part]] for part in
            ("UpperArm", "LowerArm", "Hand", "MiddleProximal", "IndexProximal", "LittleProximal")
        )
        wrist_on_bed = (offset + rotation @ wrist.head).lerp(Vector(point), weight)
        above_bed = (1 - smooth_step(BED_EDGE - .03, BED_EDGE + .08, wrist_on_bed.y)) * active
        wrist_on_bed.z += above_bed * max(0.0, .052 - wrist_on_bed.z) * (1 - weight)
        align = max(weight, above_bed * (1 - smooth_step(.066, .16, wrist_on_bed.z)))
        if align <= 0:
            continue
        pole = forearm.head - upper.head + to_rig @ Vector((0, -.03, -.17))
        aim_arm(upper, forearm, wrist, to_rig @ (wrist_on_bed - offset), pole)
        rest_forward = (middle.bone.head_local - wrist.bone.head_local).normalized()
        rest_thumb_side = (index.bone.head_local - little.bone.head_local).normalized()
        rest_up = rest_forward.cross(rest_thumb_side).normalized() * (1 if label == "right" else -1)
        palm_basis = Matrix((rest_forward, rest_up.cross(rest_forward), rest_up)).transposed()
        hand_forward = to_rig @ Vector(direction).normalized()
        up = Vector((0, 0, 1))
        mattress_basis = Matrix((hand_forward, up.cross(hand_forward), up)).transposed()
        planted_rotation = (mattress_basis @ palm_basis.transposed()).to_quaternion() @ wrist.bone.matrix_local.to_quaternion()
        orientation = wrist.matrix.to_quaternion().slerp(planted_rotation, align)
        wrist.matrix = Matrix.Translation(wrist.head) @ orientation.to_matrix().to_4x4()
        bpy.context.view_layer.update()


def guide_seat_legs(rig, humanoid, body, shoe_indices, frame, frame_count, tilt):
    swing_weight = smooth_step(10, 22, frame) * (1 - smooth_step(76, 90, frame))
    back_weight = smooth_step(69, 86, tilt)
    bend_weight = smooth_step(43, 54, frame) * (1 - smooth_step(84, 97, frame))
    if max(swing_weight, back_weight, bend_weight) <= 0.0:
        return
    offset, rotation = seat_world_transform(frame, frame_count)
    points = body.evaluated_get(bpy.context.evaluated_depsgraph_get()).data.vertices
    # Let the lower leg hang beyond the edge. Raise only the part of the shoe entering the mattress.
    shoes = {}
    for label, indices in shoe_indices.items():
        samples = [offset + rotation @ points[index].co for index in indices]
        shoes[label] = min(point.z for point in samples), min(point.y for point in samples)
    for label, side in SIDES:
        sole, near_edge = shoes[label]
        start, end = (26, 46) if label == "right" else (34, 52)
        entering = 1 - smooth_step(BED_EDGE - .025, BED_EDGE + .40, near_edge)
        swing_lift = swing_weight * smooth_step(start, end, frame) * entering * max(0.0, .026 - sole)
        shift = swing_lift * (1 - back_weight) + (.039 - sole) * back_weight
        shift *= smooth_step(0, .008, abs(shift))
        if abs(shift) < .00001 and bend_weight <= 0.0:
            continue
        thigh, shin, foot = (rig.pose.bones[humanoid[label + part]] for part in ("UpperLeg", "LowerLeg", "Foot"))
        orientation = foot.matrix.copy()
        # Once the legs cross the edge, keep the knee on the upper side of its bending plane.
        knee_direction = (shin.head - thigh.head).normalized()
        knee_pole = knee_direction.lerp(Vector((side * .20, 0.0, 1.0)).normalized(), bend_weight)
        aim_arm(thigh, shin, foot, foot.head + Vector((0, 0, shift)), knee_pole, reach_slack=.0002)
        orientation.translation = foot.head
        foot.matrix = orientation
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


def configure_presentation(rig, humanoid, tilt, roll, forward, lateral=0.0):
    root = rig.pose.bones["Root"]
    hips = rig.pose.bones[humanoid["hips"]]
    pivot = hips.head.copy()
    transform = Matrix.Rotation(radians(roll), 4, "Y") @ Matrix.Rotation(radians(tilt), 4, "X")
    root.matrix = Matrix.Translation(Vector((lateral, forward, 0))) @ transform @ Matrix.Translation(-pivot) @ root.matrix
    bpy.context.view_layer.update()


def mattress_lift(body, support_indices, tilt):
    graph = bpy.context.evaluated_depsgraph_get()
    positions = body.evaluated_get(graph).data.vertices
    # The body, heels and undergarment drive support. Loose cloth and hair are posed independently.
    # Keep feet outside the front edge free while the pelvis and hands transfer onto the bed.
    max_forward = BED_EDGE + 1.10 * min(1, max(0, (tilt - 15) / 48))
    candidates = [positions[index].co.z + max(0, positions[index].co.y - max_forward) * 4.1
                  for index in support_indices]
    return .012 - min(candidates)


def mattress_contact(rig, lift):
    root = rig.pose.bones["Root"]
    root.matrix = Matrix.Translation(Vector((0, 0, lift))) @ root.matrix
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
        shift *= smooth_step(0, .008, abs(shift))
        if abs(shift) < .00001:
            continue
        orientation = foot.matrix.copy()
        pole = shin.head - thigh.head
        aim_arm(thigh, shin, foot, foot.head + Vector((0, 0, shift)), pole, reach_slack=.0002)
        orientation.translation = foot.head
        foot.matrix = orientation
        bpy.context.view_layer.update()


def settle_roll_body(name, frame, rig, humanoid, body, torso_indices, baseline_lift, initial_clearance):
    # Let the shoulder, ribs and hip carry the body before the knees and arms move.
    vertices = body.evaluated_get(bpy.context.evaluated_depsgraph_get()).data.vertices
    bottom = min(vertices[index].co.z for index in torso_indices)
    if initial_clearance is None:
        initial_clearance = bottom + baseline_lift
    weight = smooth_step(1, 17, frame) if name == "BackToSide" else 1.0
    clearance = initial_clearance * (1 - weight) + .012 * weight
    mattress_contact(rig, clearance - bottom)
    neck, head = (rig.pose.bones[humanoid[part]] for part in ("neck", "head"))
    lift = max(0.0, .168 - head.head.z) * weight
    if lift > .001:
        orientation = head.matrix.copy()
        aim(neck, head, head.head - neck.head + Vector((0, 0, lift)))
        orientation.translation = head.head
        head.matrix = orientation
        bpy.context.view_layer.update()
    return initial_clearance


def roll_hem_regions(body, rig):
    names = [group.name for group in body.vertex_groups]
    garment_indices = {index for face in body.data.polygons if body.data.materials[face.material_index].name == "Surface_10"
                       for index in face.vertices}
    regions = []
    for side in ("L", "R"):
        for panel in ("Front", "Side", "Back"):
            prefix = f"J_Sec_{side}_Skirt{panel}"
            panel_groups = {index for index, name in enumerate(names) if name.startswith(prefix)}
            weighted = [index for index in garment_indices if
                        sum(item.weight for item in body.data.vertices[index].groups if item.group in panel_groups) > .42]
            if weighted:
                regions.append((rig.pose.bones[prefix + "1"], weighted))
    return regions


def settle_roll_hem(name, frame, body, regions):
    weight = smooth_step(3, 14, frame) if name == "BackToSide" else 1.0
    if weight <= 0.0:
        return
    vertices = body.evaluated_get(bpy.context.evaluated_depsgraph_get()).data.vertices
    # Fold the hanging fabric toward the mattress surface without raising the hips.
    # Take several of the lowest points so adjacent triangles do not pull in turn.
    contacts = [(bone, sorted((vertices[index].co.copy() for index in indices), key=lambda point: point.z)[:8])
                for bone, indices in regions]
    for bone, points in contacts:
        center = sum(points, Vector()) / len(points)
        lift = max(0.0, .022 - center.z)
        if lift > .001:
            direction = center - bone.head
            rotation = direction.rotation_difference(direction + Vector((0, 0, lift)))
            rotate_at_head(bone, Quaternion().slerp(rotation, weight))


def settle_roll_contacts(name, frame, rig, humanoid, body, shoe_indices):
    def contact_weight(begin, plant, release, end):
        return smooth_step(begin, plant, frame) * (1 - smooth_step(release, end, frame))

    if name == "BackToSide":
        # The upper foot draws in first, then holds on the mattress as the hips turn.
        weight = contact_weight(8, 17, 34, 49)
        if weight > 0.0:
            thigh, shin, foot = (rig.pose.bones[humanoid["right" + part]] for part in ("UpperLeg", "LowerLeg", "Foot"))
            body_vertices = body.evaluated_get(bpy.context.evaluated_depsgraph_get()).data.vertices
            sole = min(body_vertices[index].co.z for index in shoe_indices["right"])
            target = Vector((.112, .465, foot.head.z + .012 - sole))
            orientation = foot.matrix.copy()
            aim_arm(thigh, shin, foot, foot.head.lerp(target, weight), shin.head - thigh.head)
            orientation.translation = foot.head
            foot.matrix = orientation
            bpy.context.view_layer.update()

    # The upper palm takes part of the load before the chest rolls across it.
    # It releases gradually as both forearms take their final places by the pillow.
    palm_support = contact_weight(6, 18, 48, 70) if name == "SideToProne" else 0.0
    clearance = smooth_step(3, 14, frame) if name == "BackToSide" else 1.0
    for label, side in SIDES:
        upper, forearm, wrist, middle, index, little = (rig.pose.bones[humanoid[label + part]] for part in
            ("UpperArm", "LowerArm", "Hand", "MiddleProximal", "IndexProximal", "LittleProximal"))
        palm_weight = palm_support if side > 0 else 0.0
        target = wrist.head.lerp(Vector((-.275, -.515, .046)), palm_weight)
        target.z += clearance * max(0.0, .048 - target.z)
        elbow_floor = forearm.head.z + clearance * max(0.0, .049 - forearm.head.z)
        if (target - wrist.head).length < .001 and elbow_floor - forearm.head.z < .001:
            continue
        orientation = wrist.matrix.copy()
        pole = (forearm.head - upper.head).normalized().lerp(Vector((-.78, .15, -.75)).normalized(), palm_weight)
        aim_arm(upper, forearm, wrist, target, pole, elbow_floor)
        orientation.translation = wrist.head
        wrist.matrix = orientation
        bpy.context.view_layer.update()
        if palm_weight > 0.0:
            direction = (middle.head - wrist.head).normalized().lerp(Vector((-.13, -.97, -.025)).normalized(), palm_weight)
            aim(wrist, middle, direction)
            along_hand = (middle.head - wrist.head).normalized()
            normal = along_hand.cross((index.head - little.head).normalized()).normalized()
            up = Vector((0, 0, 1)) - along_hand * along_hand.z
            turn = normal.rotation_difference(up.normalized()).angle
            sign = 1 if along_hand.dot(normal.cross(up)) >= 0 else -1
            rotate_at_head(wrist, Quaternion(along_hand, sign * turn * palm_weight))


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


def render_preview(output, name, seated, reverse=False, seat_transfer=False):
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
    if seat_transfer:
        camera.location = (1.28, 2.28, 1.30)
        target = Vector((-.045, -.36, .15))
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
    bed_location = (SEAT_TO_MATTRESS.x, SEAT_TO_MATTRESS.y, -.06) if seat_transfer else (0, bed_center, -.06)
    bpy.ops.mesh.primitive_cube_add(size=1, location=bed_location)
    bed = bpy.context.object
    bed.dimensions = (1.80, 1.36, .12) if seat_transfer else (1.02, bed_length, .12)
    bed.data.materials.append(surface("Preview Mattress", (.04, .06, .085)))
    pillow = None
    if seat_transfer or not seated:
        pillow_location = (SEAT_TO_MATTRESS.x - .735, SEAT_TO_MATTRESS.y, .03) if seat_transfer else (0, -.735, .03)
        bpy.ops.mesh.primitive_uv_sphere_add(segments=32, ring_count=16, location=pillow_location)
        pillow = bpy.context.object
        pillow.dimensions = (.44, .63, .105) if seat_transfer else (.63, .44, .105)
        pillow.data.materials.append(surface("Preview Pillow", (.12, .17, .23)))
    scene.render.filepath = str(output / f"{name}.png")
    bpy.ops.render.render(write_still=True)
    for obj in (camera, light, bed, pillow):
        if obj:
            bpy.data.objects.remove(obj, do_unlink=True)


def write_clip(name, keyposes, poses, rig, meshes, humanoid, body, support_indices, shoe_indices, output):
    scene = bpy.context.scene
    beat_frames = CLIP_BEAT_FRAMES[name]
    source_frames = tuple(key[0] for key in keyposes)
    scene.frame_start, scene.frame_end = beat_frames[0], beat_frames[-1]
    rig.animation_data_clear()
    properties = ("location", "rotation_quaternion", "scale")
    readings = []
    torso_indices = [index for index in support_indices if .87 < body.data.vertices[index].co.z < 1.42
                     and abs(body.data.vertices[index].co.x) < .18]
    hem_regions = roll_hem_regions(body, rig) if name != "SeatToBack" else []
    phase_curve = MotionCurve(beat_frames, source_frames, settle_ends=False)
    tracks = [(bone, bone_curves(source_frames, (poses[key[1]][bone.name] for key in keyposes)))
              for bone in rig.pose.bones]
    placement_channels = [MotionCurve(source_frames, (key[i] if i < len(key) else 0.0 for key in keyposes))
                          for i in range(2, 6)]
    initial_clearance = None
    placement = []
    for frame in range(scene.frame_start, scene.frame_end + 1):
        scene.frame_set(frame)
        phase = phase_curve.sample(*curve_sample(beat_frames, frame))
        sample = curve_sample(source_frames, phase)
        sample_pose(tracks, sample)
        tilt, roll, shift, lateral = (channel.sample(*sample) for channel in placement_channels)
        configure_presentation(rig, humanoid, tilt, roll, shift, lateral)
        lift = mattress_lift(body, support_indices, tilt)
        if name == "SeatToBack":
            placement.append(seat_progress(phase, source_frames[-1]))
            initial_clearance = settle_seat_body(rig, body, torso_indices, phase, source_frames[-1], lift, initial_clearance)
        else:
            initial_clearance = settle_roll_body(name, phase, rig, humanoid, body, torso_indices, lift, initial_clearance)
        if name == "SeatToBack":
            guide_seat_legs(rig, humanoid, body, shoe_indices, phase, source_frames[-1], tilt)
            plant_seat_hands(rig, humanoid, phase, source_frames[-1])
        else:
            settle_feet(rig, humanoid, body, shoe_indices, tilt, roll)
            settle_roll_contacts(name, phase, rig, humanoid, body, shoe_indices)
            settle_roll_hem(name, phase, body, hem_regions)
        for bone in rig.pose.bones:
            for prop in properties:
                bone.keyframe_insert(prop, frame=frame, group=bone.name)
        if frame in beat_frames:
            readings.append(probe_pose(rig, meshes, humanoid, frame, name))
    rig.animation_data.action.name = name
    export_fbx(rig, [], output / f"{name}.fbx", True)
    for frame, (phase, _, tilt, roll, *_) in zip(beat_frames, keyposes, strict=True):
        scene.frame_set(frame)
        for mesh in meshes:
            if mesh.data.shape_keys:
                mesh.data.shape_keys.key_blocks["Blink"].value = int(name != "SeatToBack" or frame == scene.frame_end)
        if name == "SeatToBack":
            offset, rotation = seat_world_transform(phase, source_frames[-1])
            rig.matrix_world = Matrix.Translation(offset) @ rotation.to_matrix().to_4x4()
        render_preview(output, f"{name}_{frame:03}", tilt < 29, -133 < roll < -55, name == "SeatToBack")
    rig.matrix_world = Matrix.Identity(4)
    bpy.context.view_layer.update()
    for mesh in meshes:
        if mesh.data.shape_keys:
            mesh.data.shape_keys.key_blocks["Blink"].value = 0
    return readings, placement


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--rig-only", action="store_true")
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    source, output = args.source.resolve(), args.output.resolve()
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
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    from BindCompanionDrape import bind_drape
    bind_drape(rig, meshes)
    export_fbx(rig, meshes, output / "CompanionRig.fbx", False)
    if args.rig_only:
        return
    poses = {name: pose_model(rig, humanoid, name) for name in ("seat", "back")}
    poses.update({"seat_" + name: pose_seat_transfer(rig, humanoid, name) for name in
                  ("reach", "plant", "swing", "lower")})
    poses.update({name: pose_roll(rig, humanoid, name) for name in
                  ("gather", "drive", "side", "reach", "turn", "lower", "prone")})
    clips = {
        "SeatToBack": [(1, "seat", 0, 0, 0), (14, "seat_reach", 8, -8, 0),
                       (26, "seat_plant", 22, -18, 0), (44, "seat_swing", 34, -25, 0),
                       (63, "seat_lower", 51, -19, 0), (85, "back", 86, -7, -.127),
                       (109, "back", 90, 0, -.145)],
        "BackToSide": [(1, "back", 90, 0, -.145, 0), (17, "gather", 90, -1, -.145, -.004),
                       (34, "drive", 90, -29, -.145, -.042), (57, "side", 90, -83, -.145, -.105),
                       (79, "side", 90, -88, -.145, -.118)],
        "SideToProne": [(1, "side", 90, -88, -.145, -.118), (19, "reach", 90, -93, -.145, -.130),
                        (42, "turn", 90, -130, -.145, -.168), (65, "lower", 90, -170, -.145, -.181),
                        (88, "prone", 90, -180, -.145, -.170)],
    }
    readings = []
    seat_pivot = []
    for name, keyposes in clips.items():
        samples, placement = write_clip(name, keyposes, poses, rig, meshes, humanoid, body, support_indices, shoe_indices, output)
        readings.extend(samples)
        if placement:
            seat_pivot = placement
    (output / "motion.json").write_text(json.dumps({"fps": FPS, "samples": readings}, indent=2), encoding="utf-8")
    endpoints = {"Seated": ("SeatToBack", 1), "Back": ("SeatToBack", CLIP_BEAT_FRAMES["SeatToBack"][-1]),
                 "Side": ("BackToSide", CLIP_BEAT_FRAMES["BackToSide"][-1]),
                 "Prone": ("SideToProne", CLIP_BEAT_FRAMES["SideToProne"][-1])}
    manifest = {"fps": FPS, "rig_bounds_cm": rig_bounds,
                "clips": {name: {"start_frame": frames[0], "end_frame": frames[-1]}
                          for name, frames in CLIP_BEAT_FRAMES.items()},
                "seat_pivot": seat_pivot,
                "pose_bounds_cm": {pose: bounds_cm(next(row["forward_lateral_height_m"] for row in readings
                                                        if (row["clip"], row["frame"]) == endpoint))
                                   for pose, endpoint in endpoints.items()}}
    (output / "motion_manifest.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")


if __name__ == "__main__":
    main()
