"""Bake seated and lying variants of the Victoria Rubin VRM for the mobile build.

Run in Blender with --python BakeCompanion.py -- <Victoria_Rubin.vrm> <output>.
The output directory also receives the material manifest and full-body previews.
"""

import json
import struct
import sys
from math import radians, sqrt
from pathlib import Path

import bpy
from mathutils import Matrix, Vector


UP = Vector((0, 0, 1))
FORWARD = Vector((0, 1, 0))
BED_EDGE = .13
CONTACT = .003
MATERIALS = {}


def read_vrm(source, output):
    data = source.read_bytes()
    magic, version, length, json_length, chunk = struct.unpack_from("<4s4I", data)
    if (magic, version, length, chunk) != (b"glTF", 2, len(data), 0x4E4F534A):
        raise ValueError("Expected a glTF 2 VRM container")
    doc = json.loads(data[20:20 + json_length])
    vrm = doc["extensions"]["VRM"]
    if vrm["meta"]["title"] != "Victoria Rubin" or vrm["meta"]["licenseName"] != "CC0":
        raise ValueError("Expected the licensed Victoria Rubin source described in Content/CompanionCredits")
    glb = output / "Victoria_Rubin.glb"
    glb.write_bytes(data)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(glb))
    return doc, vrm


def rotate(bone, rotation):
    head = bone.head.copy()
    bone.matrix = Matrix.Translation(head) @ rotation.to_matrix().to_4x4() @ Matrix.Translation(-head) @ bone.matrix
    bpy.context.view_layer.update()


def aim(bone, joint, desired):
    rotation = (joint.head - bone.head).normalized().rotation_difference(desired.normalized())
    rotate(bone, rotation)


def bend_arm(upper, forearm, wrist, target, pole):
    upper_length = (forearm.head - upper.head).length
    lower_length = (wrist.head - forearm.head).length
    reach = target - upper.head
    direction = reach.normalized()
    distance = min(reach.length, upper_length + lower_length - .018)
    pole = (pole - direction * pole.dot(direction)).normalized()
    along = (upper_length**2 - lower_length**2 + distance**2) / (2 * distance)
    elbow = upper.head + direction * along + pole * sqrt(max(0.0, upper_length**2 - along**2))
    target = upper.head + direction * distance
    aim(upper, forearm, elbow - upper.head)
    aim(forearm, wrist, target - forearm.head)


def make_seated(armature, humanoid):
    bones = armature.pose.bones
    def human(name):
        return bones[humanoid[name]]

    for label, side in (("left", -1), ("right", 1)):
        thigh, shin, foot, toe = (human(label + name) for name in ("UpperLeg", "LowerLeg", "Foot", "Toes"))
        aim(thigh, shin, Vector((side * .09, 1.0, -.05)))
        aim(shin, foot, Vector((-side * .03, -.12, -1.0)))
        aim(foot, toe, Vector((side * .10, 1.0, -.42)))

        upper, forearm, wrist = (human(label + name) for name in ("UpperArm", "LowerArm", "Hand"))
        target = shin.head - FORWARD * .14 + UP * .105 + Vector((side * .025, 0, 0))
        bend_arm(upper, forearm, wrist, target, Vector((side * .9, -.38, -.36)))

    # Bring the front onto the thighs and let the back fan out behind the hips.
    for side in ("L", "R"):
        for region, angle in (("Front", 85), ("Side", 36), ("Back", -45)):
            bone = bones.get(f"J_Sec_{side}_Skirt{region}0")
            if bone:
                rotate(bone, Matrix.Rotation(radians(angle), 3, "X").to_quaternion())

    for label in ("left", "right"):
        hip = human(label + "UpperLeg").head
        knee = human(label + "LowerLeg").head
        ankle = human(label + "Foot").head
        print(f"{label} hip/knee/ankle {tuple(hip)} {tuple(knee)} {tuple(ankle)}")
        if abs(knee.z - hip.z) > .07 or knee.y - hip.y < .28 or knee.z - ankle.z < .29:
            raise ValueError("The measured leg joints do not form a seated pose")
    hips = human("hips").head
    return Vector((0, hips.y, hips.z - .125))


def make_lying(armature, humanoid):
    bones = armature.pose.bones

    def human(name):
        return bones[humanoid[name]]

    rotate(human("chest"), Matrix.Rotation(radians(5), 3, "X").to_quaternion())
    rotate(human("head"), Matrix.Rotation(radians(-8), 3, "Z").to_quaternion())
    for label, side in (("left", -1), ("right", 1)):
        thigh, shin, foot, toe = (human(label + name) for name in ("UpperLeg", "LowerLeg", "Foot", "Toes"))
        aim(thigh, shin, Vector((side * .24, 1.09 + side * .055, -1.0)))
        aim(shin, foot, Vector((-side * .10, -1.05 - side * .045, -1.0)))
        aim(foot, toe, Vector((side * .22, .93, -.37)))

        upper, forearm, wrist = (human(label + name) for name in ("UpperArm", "LowerArm", "Hand"))
        target = Vector((side * .236, .025, 1.01 + side * .025))
        bend_arm(upper, forearm, wrist, target, Vector((side, -.28, .12)))
        fingers = human(label + "MiddleProximal")
        aim(wrist, fingers, Vector((side * .08, -.05, -1.0)))

    for side in ("L", "R"):
        for region, angle in (("Front", 30), ("Side", 16)):
            bone = bones[f"J_Sec_{side}_Skirt{region}0"]
            rotate(bone, Matrix.Rotation(radians(angle), 3, "X").to_quaternion())

    # A quarter turn takes the VRM's forward axis onto bed up and the feet toward the footboard.
    return Matrix.Rotation(radians(90), 4, "X"), Vector((0, -.98, -.095))


def rest_on_bed(item, mesh, lying):
    skirt_groups = {group.index for group in item.vertex_groups if "Skirt" in group.name}
    if lying:
        for vertex, source in zip(mesh.vertices, item.data.vertices, strict=True):
            point = vertex.co
            skirt_weight = sum(group.weight for group in source.groups if group.group in skirt_groups)
            flare = max(0.0, point.z - .32)
            drape = skirt_weight * flare * flare / (flare + .035)
            point.y += drape * .95
            point.z -= drape * .90
            if point.z < CONTACT:
                # Compress material against the mattress and spread loose hair across its surface.
                if item.name == "Hair001":
                    point.x += min(CONTACT - point.z, .12) * max(-1.0, min(point.x / .09, 1.0)) * .4
                point.z = CONTACT
    elif item.name == "Body":
        for vertex, source in zip(mesh.vertices, item.data.vertices, strict=True):
            if any(group.weight > 0 and group.group in skirt_groups for group in source.groups):
                point = vertex.co
                floor = CONTACT - .45 * max(0.0, point.y - BED_EDGE)
                point.z = max(point.z, floor)


def material_manifest(doc, output):
    for index, source in enumerate(doc["materials"]):
        name = source["name"]
        material = bpy.data.materials[name]
        image = next(node.image for node in material.node_tree.nodes if node.type == "TEX_IMAGE" and node.image)
        data = image.packed_file.data
        extension = ".png" if data.startswith(b"\x89PNG") else ".jpg"
        filename = f"T_{index:02}{extension}"
        (output / filename).write_bytes(data)
        slot = f"Surface_{index:02}"
        material.name = slot
        rgba = source.get("pbrMetallicRoughness", {}).get("baseColorFactor", (1, 1, 1, 1))
        MATERIALS[slot] = dict(filename=filename, color=list(rgba[:3]), two_sided=source.get("doubleSided", False),
                               cutoff=0 if source.get("alphaMode", "OPAQUE") == "OPAQUE" else .30)
    (output / "materials.json").write_text(json.dumps(MATERIALS, indent=2), encoding="utf-8")


def export_pose(name, meshes, transform, origin, lying, output):
    bpy.context.view_layer.update()
    graph = bpy.context.evaluated_depsgraph_get()
    baked = []
    for item in meshes:
        evaluated = item.evaluated_get(graph)
        mesh = bpy.data.meshes.new_from_object(evaluated, preserve_all_data_layers=True, depsgraph=graph)
        mesh.transform(Matrix.Translation(-origin) @ transform @ evaluated.matrix_world)
        rest_on_bed(item, mesh, lying)
        obj = bpy.data.objects.new(item.name + "_Baked", mesh)
        bpy.context.scene.collection.objects.link(obj)
        baked.append(obj)

    bpy.ops.object.select_all(action="DESELECT")
    for obj in baked:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = baked[0]
    bpy.ops.object.join()
    joined = bpy.context.view_layer.objects.active
    joined.name = name
    # FBX reverses the Blender Y axis in UE. Bake the seated forward direction onto +X.
    forward_to_x = Matrix.Rotation(radians(-90), 4, "Z")
    joined.data.transform(forward_to_x)
    bpy.ops.export_scene.fbx(filepath=str(output / f"{name}.fbx"), use_selection=True,
                              object_types={"MESH"}, axis_forward="-Y", axis_up="Z", bake_anim=False,
                              mesh_smooth_type="FACE")
    joined.data.transform(forward_to_x.inverted())
    return joined


def make_preview(name, output, pose, source_meshes, lying, side=False):
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x = 680
    scene.render.resolution_y = 680
    scene.render.resolution_percentage = 100
    if not scene.world:
        scene.world = bpy.data.worlds.new("Preview")
    scene.world.color = (.08, .08, .08)
    for source in source_meshes:
        source.hide_render = True
    camera = bpy.data.objects.new("Preview Camera", bpy.data.cameras.new("Preview Camera"))
    if lying:
        target = Vector((0, 0, .05))
        camera.location = (2.12, .50, .68) if side else (1.55, 1.24, 2.1)
        scale = 2.03
    else:
        target = Vector((0, .09, .13))
        camera.location = (2.4, .70, .49) if side else (1.0, 2.20, 1.15)
        scale = 1.50
    camera.rotation_euler = (target - camera.location).to_track_quat("-Z", "Y").to_euler()
    camera.data.type = "ORTHO"
    camera.data.ortho_scale = scale
    scene.collection.objects.link(camera)
    scene.camera = camera
    light = bpy.data.objects.new("Preview Key", bpy.data.lights.new("Preview Key", "AREA"))
    light.data.energy = 290
    light.data.shape = "DISK"
    light.data.size = 3
    light.location = (-1.3, 1.8, 2.45)
    light.rotation_euler = (-light.location).to_track_quat("-Z", "Y").to_euler()
    scene.collection.objects.link(light)
    bed_length = 1.98 if lying else 1.30
    bed_center = 0 if lying else BED_EDGE - bed_length * .5
    bpy.ops.mesh.primitive_cube_add(size=1, location=(0, bed_center, -.065))
    bed = bpy.context.object
    bed.dimensions = (1.04, bed_length, .13)
    bed_material = bpy.data.materials.get("Preview Mattress") or bpy.data.materials.new("Preview Mattress")
    bed_material.use_nodes = True
    shader = bed_material.node_tree.nodes.get("Principled BSDF")
    shader.inputs["Base Color"].default_value = (.037, .055, .084, 1)
    shader.inputs["Roughness"].default_value = .85
    bed.data.materials.append(bed_material)
    scene.render.filepath = str(output / (name + ("-Contact" if side else "") + ".png"))
    bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(bed, do_unlink=True)
    bpy.data.objects.remove(light, do_unlink=True)
    bpy.data.objects.remove(camera, do_unlink=True)


def describe_bounds(pose, lying):
    points = [vertex.co for vertex in pose.data.vertices]
    bounds = [[round(get(values), 4) for get in (min, max)] for values in zip(*points)]
    contact = sum(abs(point.z) <= .011 and (lying or point.y <= BED_EDGE) for point in points)
    if contact < 10 or any(point.z < -.014 and (lying or point.y <= BED_EDGE) for point in points):
        raise ValueError(f"{pose.name}: mattress support check failed")
    result = {"forward_m": bounds[1], "lateral_m": bounds[0], "height_m": bounds[2], "contact_vertices": contact}
    if lying:
        support = {label: [point for point in points if lo <= point.y <= hi and point.z <= .011]
                   for label, lo, hi in (("head", -.8, -.43), ("torso", -.43, .16), ("heels", .46, .8))}
        if not all(support.values()):
            raise ValueError(f"{pose.name}: the head, torso and heels must each reach the mattress")
        result["contacts_forward_m"] = {label: [round(min(point.y for point in vertices), 4),
                                                round(max(point.y for point in vertices), 4)]
                                        for label, vertices in support.items()}
    return result


def main():
    source, output = (Path(value).resolve() for value in sys.argv[sys.argv.index("--") + 1:])
    output.mkdir(parents=True, exist_ok=True)
    doc, vrm = read_vrm(source, output)
    humanoid = {item["bone"]: doc["nodes"][item["node"]]["name"] for item in vrm["humanoid"]["humanBones"]}
    meshes = [bpy.data.objects[node["name"]] for node in doc["nodes"] if "mesh" in node and "skin" in node]
    for obj in bpy.context.scene.objects:
        if obj.type == "MESH" and obj not in meshes:
            obj.hide_render = True
    armature = next(item for item in bpy.context.scene.objects if item.type == "ARMATURE")
    material_manifest(doc, output)
    blink = next(group for group in vrm["blendShapeMaster"]["blendShapeGroups"] if group["presetName"] == "blink")
    bounds = {}
    for lying in (False, True):
        for bone in armature.pose.bones:
            bone.matrix_basis = Matrix.Identity(4)
        bpy.context.view_layer.update()
        if lying:
            transform, origin = make_lying(armature, humanoid)
        else:
            transform, origin = Matrix.Identity(4), make_seated(armature, humanoid)
        for closed in (False, True):
            name = ("Lying" if lying else "Seated") + ("Closed" if closed else "Open")
            for binding in blink["binds"]:
                node = next(node for node in doc["nodes"] if node.get("mesh") == binding["mesh"])
                shapes = bpy.data.objects[node["name"]].data.shape_keys.key_blocks
                shapes[binding["index"] + 1].value = binding["weight"] * .01 if closed else 0
            pose = export_pose(name, meshes, transform, origin, lying, output)
            bounds[name] = describe_bounds(pose, lying)
            make_preview(name, output, pose, meshes, lying)
            if not closed:
                make_preview(name, output, pose, meshes, lying, side=True)
            bpy.data.objects.remove(pose, do_unlink=True)
    (output / "bounds.json").write_text(json.dumps(bounds, indent=2), encoding="utf-8")


main()
