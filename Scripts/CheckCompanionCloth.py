"""Replay a CaptureCloth or CaptureApproach CSV against the matching, unposed FBX.
Run inside Blender with --background --factory-startup --python-exit-code 1.
This checks linear skinning on the CPU, not the final mobile GPU vertex stream.
"""
import argparse
import csv
from pathlib import Path
import sys

import bpy
import numpy as np
from mathutils import Quaternion
from mathutils.bvhtree import BVHTree


def read(path):
    with path.open(encoding="utf-8-sig", newline="") as source:
        return list(csv.DictReader(source))


def transforms(row, joints):
    def values(name, suffixes):
        return [float(row[f"{name}_{s}"]) for s in suffixes]

    positions = np.array([values(n, "xyz") for n in joints])
    axes = np.array([Quaternion(values(n, ("qw", "qx", "qy", "qz"))).normalized().to_matrix() for n in joints])
    scales = np.array([values(n, ("sx", "sy", "sz")) for n in joints])
    return positions, axes * scales[:, None, :]


def load_mesh(path, bind):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=str(path.resolve()))
    rig, = [o for o in bpy.data.objects if o.type == "ARMATURE"]
    bones = {b.name.replace(".", "_"): b for b in rig.data.bones}
    joints = [name for name in bones if name + "_qw" in bind]
    if sum(n.startswith("PS_Drape_") for n in joints) != 64:
        raise ValueError("Expected all 64 cloth joints in both the FBX and the capture")

    # Register Blender's bone heads to the UE reference pose, independent of
    # the FBX axis conversion, unit scale and bone roll.
    ref, axes = transforms(bind, joints)
    heads = np.array([tuple(rig.matrix_world @ bones[n].head_local) for n in joints])
    x, y = heads - heads.mean(0), ref - ref.mean(0)
    u, s, v = np.linalg.svd(x.T @ y)
    fit = (u @ v) * (s.sum() / np.sum(x * x))
    if np.linalg.norm(x @ fit - y, axis=1).max() > 0.025:
        raise ValueError("Capture and FBX have different bind poses")

    meshes = [o for o in bpy.data.objects if o.type == "MESH"]
    separate_skin = any(o.name.lower() == "body_base" for o in meshes)
    lookup = {name: i for i, name in enumerate(joints)}
    vertices, influences, fabric, legs = [], [], [], []
    for obj in meshes:
        offset = len(vertices)
        groups = [g.name.replace(".", "_") for g in obj.vertex_groups]
        cloth, skin, missing = np.zeros((3, len(obj.data.vertices)))
        for vertex in obj.data.vertices:
            vertices.append(tuple(obj.matrix_world @ vertex.co))
            weights = {}
            total = sum(g.weight for g in vertex.groups)
            for group in vertex.groups:
                if group.weight <= 0.000001:
                    continue
                weight = group.weight / total
                name = groups[group.group]
                if name.startswith(("PS_Drape_", "Ribbon_Cardigan_")):
                    cloth[vertex.index] += weight
                if "UpperLeg" in name or "LowerLeg" in name:
                    skin[vertex.index] += weight
                if name in lookup:
                    weights[lookup[name]] = weight
                else:
                    missing[vertex.index] += weight
            influences.append(weights)
        obj.data.calc_loop_triangles()
        for triangle in obj.data.loop_triangles:
            ids = list(triangle.vertices)
            # Skip sleeve and upper torso seams outside the captured joints.
            if max(missing[ids]) > 0.0001:
                continue
            if max(cloth[ids]) > 0.05:
                fabric.append([offset + i for i in ids])
            is_skin = obj.name.lower() == "body_base" if separate_skin else triangle.material_index == 0
            if is_skin and max(skin[ids]) > 0.15:
                legs.append([offset + i for i in ids])
    if not fabric or not legs:
        raise ValueError("No usable garment or leg triangles")
    used, indices = np.unique(fabric + legs, return_inverse=True)
    triangles = indices.reshape(-1, 3)
    points = (np.array(vertices)[used] - heads.mean(0)) @ fit + ref.mean(0)
    source, joint, weight = zip(*((i, j, w) for i, k in enumerate(used)
                                  for j, w in influences[k].items() if w > 0.000001))
    source, joint = np.array(source), np.array(joint)
    total = np.bincount(source, weights=weight, minlength=len(used))
    if total.min() < 0.99:
        raise ValueError("Missing transforms for active skin weights")
    weights = np.array(weight) / total[source]
    local = np.einsum("ijk,ik->ij", np.linalg.inv(axes)[joint], points[source] - ref[joint])

    def pose(row):
        origins, rotations = transforms(row, joints)
        moved = np.einsum("ijk,ik->ij", rotations[joint], local) + origins[joint]
        return np.stack([np.bincount(source, weights=d * weights) for d in moved.T], axis=1)

    return pose, triangles[:len(fabric)], triangles[len(fabric):]


def audit(mesh, trace):
    bind, = read(trace.with_name(trace.stem + "-bind.csv"))
    pose, fabric, legs = load_mesh(mesh, bind)
    garment = np.unique(fabric)
    rows = read(trace)
    if not rows or rows[0]["phase"] not in ("seat", "stand"):
        raise ValueError("Expected a cloth or approach capture")
    fabric, legs = fabric.tolist(), legs.tolist()
    report = []
    for i, row in enumerate(rows):
        points = pose(row)
        xyz = points.tolist()
        skirt = BVHTree.FromPolygons(xyz, fabric, all_triangles=True)
        skin = BVHTree.FromPolygons(xyz, legs, all_triangles=True)
        contacts = len({a for a, _ in skirt.overlap(skin)})
        # Both desktop fixtures use a 200 x 137 cm mattress centred at XY=(0,0).
        x, y, z = points[garment].T
        gap = z[(abs(x) <= 100.) & (abs(y) <= 68.5)] - float(row["bed_z"])
        report.append((i, row["seconds"], row["phase"], contacts, round(gap.min(), 4) if gap.size else None))

    out = trace.with_name(trace.stem + "-contacts.csv")
    with out.open("w", newline="", encoding="utf-8") as stream:
        writer = csv.writer(stream)
        writer.writerow(("frame", "seconds", "phase", "intersecting_garment_faces", "lowest_vertex_above_bed_cm"))
        writer.writerows(report)
    minimum = min((r[4] for r in report if r[4] is not None), default=None)
    print(f"{trace.stem}: {len(fabric)} garment and {len(legs)} leg faces, "
          f"{sum(r[3] > 0 for r in report)}/{len(report)} frames with intersections, minimum bed gap {minimum} cm")
    print(out)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("mesh", type=Path)
    parser.add_argument("trace", nargs="+", type=Path)
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    for path in args.trace:
        audit(args.mesh, path)
