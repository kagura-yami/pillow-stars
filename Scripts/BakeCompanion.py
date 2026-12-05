"""Bake the licensed Victoria Rubin VRM into two seated meshes for the mobile build.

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
        a = (forearm.head - upper.head).length
        b = (wrist.head - forearm.head).length
        target = shin.head - FORWARD * .14 + UP * .105 + Vector((side * .025, 0, 0))
        direction = (target - upper.head).normalized()
        distance = min((target - upper.head).length, a + b - .018)
        pole = Vector((side * .9, -.38, -.36))
        pole = (pole - direction * pole.dot(direction)).normalized()
        along = (a*a - b*b + distance*distance) / (2*distance)
        elbow = upper.head + direction * along + pole * sqrt(max(0.0, a*a - along*along))
        target = upper.head + direction * distance
        aim(upper, forearm, elbow - upper.head)
        aim(forearm, wrist, target - forearm.head)

    # The dress has independent skirt bones. Lay its front over the thighs.
    for side in ("L", "R"):
        for region, angle in (("Front", 73), ("Side", 52), ("Back", 12)):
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


def export_pose(name, meshes, origin, output):
    bpy.context.view_layer.update()
    graph = bpy.context.evaluated_depsgraph_get()
    baked = []
    for item in meshes:
        evaluated = item.evaluated_get(graph)
        mesh = bpy.data.meshes.new_from_object(evaluated, preserve_all_data_layers=True, depsgraph=graph)
        mesh.transform(Matrix.Translation(-origin) @ evaluated.matrix_world)
        obj = bpy.data.objects.new(item.name + "_Seated", mesh)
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


def make_preview(name, output, pose, source_meshes):
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x = 680
    scene.render.resolution_y = 680
    scene.render.resolution_percentage = 100
    scene.world = bpy.data.worlds.new("Preview")
    scene.world.color = (.115, .115, .115)
    for source in source_meshes:
        source.hide_render = True
    camera = bpy.data.objects.new("Preview Camera", bpy.data.cameras.new("Preview Camera"))
    camera.location = (1.0, 2.20, 1.15)
    camera.rotation_euler = (Vector((0, .14, .12)) - camera.location).to_track_quat("-Z", "Y").to_euler()
    camera.data.type = "ORTHO"
    camera.data.ortho_scale = 1.53
    scene.collection.objects.link(camera)
    scene.camera = camera
    light = bpy.data.objects.new("Preview Key", bpy.data.lights.new("Preview Key", "AREA"))
    light.data.energy = 370
    light.data.shape = "DISK"
    light.data.size = 3
    light.location = (-1.3, 1.8, 2.45)
    light.rotation_euler = (-light.location).to_track_quat("-Z", "Y").to_euler()
    scene.collection.objects.link(light)
    scene.render.filepath = str(output / (name + ".png"))
    bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(light, do_unlink=True)
    bpy.data.objects.remove(camera, do_unlink=True)
    pose.hide_render = True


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
    origin = make_seated(armature, humanoid)
    material_manifest(doc, output)
    blink = next(group for group in vrm["blendShapeMaster"]["blendShapeGroups"] if group["presetName"] == "blink")
    for name, closed in (("SeatedOpen", False), ("SeatedClosed", True)):
        for binding in blink["binds"]:
            node = next(node for node in doc["nodes"] if node.get("mesh") == binding["mesh"])
            shapes = bpy.data.objects[node["name"]].data.shape_keys.key_blocks
            shapes[binding["index"] + 1].value = binding["weight"] * .01 if closed else 0
        pose = export_pose(name, meshes, origin, output)
        make_preview(name, output, pose, meshes)


main()
