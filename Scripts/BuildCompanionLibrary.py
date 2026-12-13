"""Bake compact motion channels from the 2010 CMU MotionBuilder BVH release.

blender -b -t 2 --python-exit-code 1 --python Scripts/BuildCompanionLibrary.py -- <take-directory>
Raw captures stay outside Content. See Content/CompanionCredits/ATTRIBUTION.txt.
"""

import hashlib
import math
from pathlib import Path
import sys

from mathutils import Vector

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "Scripts"))
from BakeCompanionWalk import Capture

CHECKSUMS = {
    "16_33": "e4600cd3ab9bc61ce24d15fd40d07bcd1e8782c0bccc5899a4e8bdc12c97d240",
    "86_09": "9c4138c29a481dd3ac87eeaf827c5c8e403351a16a0c2644cca367f8847df4b4",
    "143_18": "1b55e3b6fe9254c14acc5cc53cd6e8ede16d21682029c4ccf56d374d612f508f",
    "111_12": "6aff7f1e59757f8aae63f07e9a94bed9305779fdd4e521f90d27363a457f6a1e",
    "111_21": "42ac493ebb79b66a1952ff6282bf6f4059c84a630500fa0d9f6ddbdd117cd158",
}
COUNT = 33


def windows(directory, name, first, last):
    path = directory / (name + ".bvh")
    if hashlib.sha256(path.read_bytes()).hexdigest() != CHECKSUMS[name]:
        raise ValueError(f"Unexpected capture {path}")
    clip = Capture(path)
    assert abs(clip.interval * 120 - 1) < .001
    # Filter positions after forward kinematics, never average Euler angles.
    frames = [clip.world_samples(row) for row in clip.rows[first - 10:last + 11]]
    for i in range(COUNT):
        center = 10 + (last - first) * i / (COUNT - 1)
        window = range(round(center) - 10, round(center) + 11)
        weights = [math.exp(-.5 * ((k - center) / 4.5) ** 2) for k in window]
        yield [frames[k] for k in window], weights


def samples(directory, name, first, last):
    for frames, weights in windows(directory, name, first, last):
        yield {joint: sum((frame[joint].translation * w for frame, w in zip(frames, weights)), Vector())
               / sum(weights) for joint in ("Hips", "LeftArm", "RightArm", "LeftUpLeg", "RightUpLeg",
                                            "LeftHand", "RightHand", "Neck", "Head")}


def normalized(values):
    return [max(0, min(1, (v - values[0]) / (values[-1] - values[0]))) for v in values]


def residual(values):
    # Retain motion between the samples but hand back both exact clip endpoints.
    return [v - (values[0] + i / (COUNT - 1) * (values[-1] - values[0])) for i, v in enumerate(values)]


def elevation(v):
    return math.degrees(math.asin(max(-1, min(1, v.normalized().y))))


def bake(directory):
    walk = list(samples(directory, "16_33", 134, 244))
    # Distance covered in the last step, indexed by remaining distance rather
    # than elapsed time so a blocked walker never advances on the spot.
    path = normalized([p["Hips"].z for p in walk])
    velocity = [path[min(i + 2, COUNT - 1)] - path[max(i - 2, 0)] for i in range(COUNT)]
    speed = [min(1, v * 4 / min(4, i + 2, COUNT + 1 - i) / max(velocity)) for i, v in enumerate(velocity)]
    limits = []
    for i in range(COUNT):
        distance = 1 - i / (COUNT - 1)
        k = next(k for k in range(1, COUNT) if path[k] >= distance)
        t = (distance - path[k - 1]) / (path[k] - path[k - 1])
        limits.append(max(limits[-1] if limits else 0, speed[k - 1] * (1 - t) + speed[k] * t))
    yield "StopSpeed", limits

    seat = list(samples(directory, "143_18", 52, 212))
    back = seat[-1]["Hips"] - seat[0]["Hips"]
    back.y = 0
    back.normalize()
    yield "SeatTravel", normalized([p["Hips"].dot(back) for p in seat])
    yield "SeatDrop", normalized([p["Hips"].y for p in seat])
    for name, axis in (("SeatLean", "Neck"), ("SeatHead", "Head")):
        vectors = [p[axis] - p["Neck" if axis == "Head" else "Hips"] for p in seat]
        yield name, residual([math.degrees(math.atan2(-v.dot(back), v.y)) for v in vectors])
    for side in ("Left", "Right"):
        reach = residual([(p["Hips"] - p[side + "Hand"]).dot(back) for p in seat])
        yield side + "Reach", [v / max(reach) for v in reach]

    recline = list(samples(directory, "111_12", 660, 1128))
    yield "Recline", normalized([elevation(p["Neck"] - p["Hips"]) for p in recline])
    yield "ElbowSupport", residual([elevation(p["LeftArm"] - p["RightArm"]) for p in recline])
    roll = list(samples(directory, "111_21", 957, 1220))
    shoulders = [elevation(p["RightArm"] - p["LeftArm"]) for p in roll]
    hips = [elevation(p["RightUpLeg"] - p["LeftUpLeg"]) for p in roll]
    yield "Roll", normalized([.35 * a + .65 * b for a, b in zip(shoulders, hips)])
    yield "RibLead", residual([a - b for a, b in zip(shoulders, hips)])

    # In this seated section the subject faces -X, with +Y up and -Z right.
    # Average the world axes before computing small relative rotations. These
    # are two independent gestures, not a looping scan of the whole room.
    for name, first, last in (("Survey", 1370, 1578), ("Settle", 2100, 2780)):
        poses = list(windows(directory, "86_09", first, last))
        for bone, label in (("Spine1", "Chest"), ("Head", "Head")):
            rotations = []
            for frames, weights in poses:
                matrix = sum((frame[bone].to_3x3() * w for frame, w in zip(frames, weights)),
                             frames[0][bone].to_3x3() * 0.0)
                rotations.append(matrix.normalized().to_quaternion())
            ref = rotations[0].inverted()
            turns = [(q @ ref).to_euler('XYZ') for q in rotations]
            for axis, suffix in enumerate(("Roll", "Yaw", "Pitch")):
                curve = [-math.degrees(turn[axis]) for turn in turns]
                curve[0] = 0.0
                yield name + label + suffix, residual(curve) if name == "Survey" else curve


def main():
    source = Path(sys.argv[sys.argv.index("--") + 1])
    lines = ["// Generated by Scripts/BuildCompanionLibrary.py from CMU motion capture.",
             "// Attribute and reproduce using Content/CompanionCredits/ATTRIBUTION.txt.", ""]
    for name, values in bake(source):
        assert len(values) == COUNT and all(math.isfinite(v) for v in values)
        lines += [f"constexpr float {name}[] =", "{"]
        for start in range(0, COUNT, 8):
            lines.append("    " + ", ".join(f"{v:.5f}f" for v in values[start:start + 8]) + ",")
        lines += ["};", ""]
        print(name, " ".join(f"{v:.2f}" for v in values[::4]))
    destination = ROOT / "Source/PillowStars/Private/PillowStarsMotionSamples.inl"
    destination.write_text("\n".join(lines), encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
