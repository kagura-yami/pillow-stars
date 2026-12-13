"""Bind a light, closed cloth cage to the original garment without changing its triangles or UVs."""
from math import atan2, cos, sin, tau

import bpy
from mathutils import Vector

COLUMNS = 16
ROWS = 4
HIPS = "J_Bip_C_Hips"


def bind_drape(rig, meshes):
    # Distances are in the normalized humanoid bind pose (cm). Each profile
    # gives the waist and hem cross sections: front radius, back radius,
    # half-width, height relative to the hips. The top is fixed to Hips.
    if rig.data.bones.get("J_Sec_L_SkirtFront1"):
        top, hem = (12., 10., 14., 9.), (22., 29., 31., -30.)
    elif rig.data.bones.get("Skirt_6_L"):
        top, hem = (9., 11., 15., 7.), (15., 24., 29., -26.)
    elif rig.data.bones.get("Skirt_1_L"):
        top, hem = (8., 10., 13., 7.), (15., 27., 28., -24.)
    else:
        return

    def profile(t):
        return [a + t * (b - a) for a, b in zip(top, hem)]

    def joint(row, col):
        return f"PS_Drape_{row}_{col % COLUMNS:02}"

    origin = rig.data.bones[HIPS].head_local.copy()
    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.object.mode_set(mode="EDIT")
    bones = rig.data.edit_bones
    for row in range(1, ROWS + 1):
        front, back, width, z = profile(row / ROWS)
        for col in range(COLUMNS):
            angle = col * tau / COLUMNS
            radius = front if cos(angle) > 0 else back
            bone = bones.new(joint(row, col))
            # Blender +Y maps to UE +X, +X to UE +Y.
            bone.head = origin + Vector((width * sin(angle), radius * cos(angle), z)) * .01
            bone.tail = bone.head + Vector((0., 0., -.012))
            bone.parent = bones[HIPS]
    bpy.ops.object.mode_set(mode="OBJECT")

    count = 0
    for mesh in meshes:
        groups = mesh.vertex_groups
        cloth = {g.index for g in groups if "Skirt" in g.name}
        ties = {g.index: g.name.split("_")[2] for g in groups if g.name.startswith("Ribbon_Cardigan_")}
        if not cloth:
            continue
        local = rig.matrix_world.inverted() @ mesh.matrix_world
        for v in mesh.data.vertices:
            # A long cardigan tie is not part of the hem. Preserve the artist's
            # chain weights, redirecting the old skirt's share to the knot.
            ribbon = [g for g in v.groups if g.group in ties and g.weight > .0001]
            if ribbon:
                side = ties[max(ribbon, key=lambda g: g.weight).group]
                residual = max(0., 1. - sum(g.weight for g in ribbon))
                for old in [g.group for g in v.groups if g.group not in ties]:
                    groups[old].remove([v.index])
                if residual > .00001:
                    groups[f"Ribbon_Cardigan_{side}_Root"].add([v.index], residual, "ADD")
                continue
            if not any(g.group in cloth and g.weight > .0001 for g in v.groups):
                continue
            y, x, z = (local @ v.co - origin) * 100.
            t = min(1., (top[3] - z) / (top[3] - hem[3]))
            if t <= 0:
                continue
            front, back, width, _ = profile(t)
            angle = atan2(y / width, x / (front if x >= 0 else back)) % tau
            column = angle * COLUMNS / tau
            row = t * ROWS
            i, j = min(ROWS - 1, int(row)), int(column)
            weights = {}
            for r, wr in ((i, 1. - (row - i)), (i + 1, row - i)):
                for c, wc in ((j, 1. - (column - j)), (j + 1, column - j)):
                    name = joint(r, c) if r else HIPS
                    weights[name] = weights.get(name, 0.) + wr * wc
            for old in [g.group for g in v.groups]:
                groups[old].remove([v.index])
            for name, weight in weights.items():
                if weight > .00001:
                    (groups.get(name) or groups.new(name=name)).add([v.index], weight, "REPLACE")
            count += 1
    if count < 100:
        raise RuntimeError(f"Could not find the weighted skirt on {rig.name}")
    print(f"PILLOW_DRAPE_BOUND {count} vertices, {ROWS * COLUMNS} moving samples")
