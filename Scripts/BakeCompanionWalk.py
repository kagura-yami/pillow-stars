"""Retarget a complete CMU walk cycle to Victoria's existing Blender/Unreal rig.

blender -b -t 2 --python Scripts/BakeCompanionWalk.py -- <VRM> <BVH> <output>
The BVH must be from Bruce Hahne's MotionBuilder conversion of the CMU data.
"""

import argparse
import json
import math
from pathlib import Path
import sys

import bpy
from mathutils import Matrix, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
from BakeCompanionMotion import aim, aim_arm, export_fbx, load_avatar, reset, smooth_step


FPS = 30
SIDES = ('left', 'right')
UP = Vector((0, 0, 1))
FORWARD = Vector((0, 1, 0))
CAPTURE_AXES = Matrix(((-1, 0, 0), (0, 0, 1), (0, 1, 0)))
LANDMARKS = ('hips', 'chest', 'head', 'leftLowerLeg', 'rightLowerLeg',
             'leftFoot', 'rightFoot', 'leftToes', 'rightToes', 'leftHand', 'rightHand')


class Capture:
    def __init__(self, filename):
        self.joints = {}
        self.width = 0
        hierarchy, samples = filename.read_text().split('MOTION', 1)
        tokens = iter(hierarchy.replace('{', ' { ').replace('}', ' } ').split())
        if next(tokens) != 'HIERARCHY' or next(tokens) != 'ROOT':
            raise ValueError('Expected a BVH skeleton')
        self.read_joint(next(tokens), None, tokens)
        count, rate, *frames = samples.strip().splitlines()
        self.interval = float(rate.split()[-1])
        self.rows = [tuple(map(float, frame.split())) for frame in frames]
        if len(self.rows) != int(count.split()[-1]) or any(len(row) != self.width for row in self.rows):
            raise ValueError('BVH sample count does not match the hierarchy')

    def read_joint(self, name, parent, tokens):
        if next(tokens) != '{' or next(tokens) != 'OFFSET':
            raise ValueError(f'Missing offset for {name}')
        offset = Vector([float(next(tokens)) for _ in range(3)])
        token = next(tokens)
        channels = {}
        if token == 'CHANNELS':
            for _ in range(int(next(tokens))):
                channels[next(tokens)] = self.width
                self.width += 1
            token = next(tokens)
        self.joints[name] = (parent, offset, channels)
        while token in ('JOINT', 'End'):
            child = next(tokens)
            self.read_joint(name + '_tip' if token == 'End' else child, name, tokens)
            token = next(tokens)
        if token != '}':
            raise ValueError(f'Unexpected BVH token {token}')

    def world_samples(self, row):
        world = {}
        for name, (parent, offset, channels) in self.joints.items():
            local = Matrix.Identity(4)
            position = offset.copy()
            for channel, index in channels.items():
                axis = channel[0].upper()
                if channel.endswith('position'):
                    position['XYZ'.index(axis)] += row[index]
                else:
                    local @= Matrix.Rotation(math.radians(row[index]), 4, axis)
            local.translation = position
            world[name] = world[parent] @ local if parent else local
        return world


def axes_for_cycle(start_pose, end_pose):
    travel = CAPTURE_AXES @ (end_pose['Hips'].translation - start_pose['Hips'].translation)
    travel.z = 0
    return travel.rotation_difference(FORWARD).to_matrix() @ CAPTURE_AXES


def find_cycle(capture, samples):
    # Relative ankle extension peaks once per stride. Compare strikes of the same
    # foot, check that the other leg swings in between, and favor straight travel.
    gap = max(1, round(.047 / capture.interval))
    scores = []
    for side in ('Left', 'Right'):
        relative = []
        for pose in samples:
            hips = pose['Hips'].translation
            heading = pose['LeftToeBase'].translation - pose['LeftFoot'].translation
            heading += pose['RightToeBase'].translation - pose['RightFoot'].translation
            heading.y = 0
            relative.append((pose[side + 'Foot'].translation - hips).dot(heading.normalized()))
        peaks = [i for i in range(gap + 1, len(samples) - gap - 1)
                 if relative[i] == max(relative[i - gap:i + gap + 1])]
        for first, last in zip(peaks, peaks[1:]):
            duration = (last - first) * capture.interval
            a, b = samples[first], samples[last]
            delta = b['Hips'].translation - a['Hips'].translation
            delta.y = 0
            leg_length = sum(capture.joints[name][1].length for name in ('LeftLeg', 'LeftFoot'))
            travel = delta.length / leg_length
            if not .85 <= duration <= 1.65 or not .75 <= travel <= 1.9:
                continue
            if relative[first] - min(relative[first:last]) < leg_length * .38:
                continue
            joint_names = ('LeftFoot', 'RightFoot', 'LeftLeg', 'RightLeg', 'LeftHand', 'RightHand', 'Head')
            mismatch = sum(((b[name].translation - b['Hips'].translation)
                            - (a[name].translation - a['Hips'].translation)).length for name in joint_names) / leg_length
            initial_forward = CAPTURE_AXES @ (a['LeftToeBase'].translation - a['LeftFoot'].translation)
            initial_forward.z = 0
            direction = (CAPTURE_AXES @ delta).normalized()
            if direction.dot(initial_forward.normalized()) < .80:
                continue
            jitter = 0.0
            for frame in range(first + gap, last - gap):
                movement = samples[frame + gap]['Hips'].translation - samples[frame - gap]['Hips'].translation
                movement.y = 0
                jitter += (1.0 - movement.normalized().dot(delta.normalized())) / (last - first)
            scores.append((mismatch + 3.0 * jitter + .30 * abs(duration - 1.20), first, last, side))
    if not scores:
        raise ValueError('No straight, sustained walk cycle in the BVH frames')
    return min(scores)


def retime(samples, first, last, count, phase, axes):
    time = first + phase * (last - first) / count
    index = math.floor(time)
    fraction = time - index
    previous, following = samples[index], samples[min(index + 1, len(samples) - 1)]
    return {name: (axes @ (transform.translation.lerp(following[name].translation, fraction)),
                   axes @ transform.to_quaternion().slerp(following[name].to_quaternion(), fraction).to_matrix())
            for name, transform in previous.items()}


def close_cycle(samples, stride):
    # Distribute the small closure discrepancy over both ends while keeping the
    # middle section of the capture intact. Quaternions take the shortest path.
    start, end = samples[0].copy(), samples[-1].copy()
    window = min(6, (len(samples) - 1) // 4)
    for offset in range(window):
        fraction = offset / window
        weight = .5 * (1.0 - fraction * fraction * (3.0 - 2.0 * fraction))
        for i, sign in ((offset, 1), (len(samples) - 1 - offset, -1)):
            for name, (point, rotation) in samples[i].items():
                displacement = end[name][0] - start[name][0] - stride
                delta = (end[name][1] @ start[name][1].transposed()).to_quaternion()
                correction = delta if sign > 0 else delta.inverted()
                samples[i][name] = (point + sign * weight * displacement,
                                    Matrix.Identity(3).to_quaternion().slerp(correction, weight).to_matrix() @ rotation)


def place_rotation(bone, rotation, position=None):
    matrix = rotation.to_4x4()
    matrix.translation = bone.head if position is None else position
    bone.matrix = matrix
    bpy.context.view_layer.update()


def rest_direction(bone, child):
    return child.bone.head_local - bone.bone.head_local


def transfer(bone, name, source, reference, amount=1.0):
    delta = (source[name][1] @ reference[name][1].transposed()).to_quaternion()
    difference = Matrix.Identity(3).to_quaternion().slerp(delta, amount).to_matrix()
    place_rotation(bone, difference @ bone.bone.matrix_local.to_3x3())


def shared_height(mesh, footwear):
    skin = mesh.evaluated_get(bpy.context.evaluated_depsgraph_get()).data.vertices
    return {side: min(skin[i].co.z for i in indices) for side, indices in footwear.items()}


def keep_sleeves_clear(joints, side, upper, forearm, hand):
    # The motion capture performer wore trousers, while this avatar's skirt
    # flares out across the hand's natural swing. Preserve its timing and move
    # the wrist outward only as far as required to clear the skirt.
    hips = joints['hips'].head
    wrist = hand.head.copy()
    sign = -1 if side == 'left' else 1
    front = (wrist.y - hips.y - .008) / .29
    vertical = (wrist.z - hips.z + .13) / .27
    width = .247 * math.sqrt(max(0.0, 1.0 - front * front - vertical * vertical))
    distance = sign * (wrist.x - hips.x)
    clearance = max(0.0, width - distance)
    if clearance < .001:
        return
    wrist.x += sign * clearance
    orientation = hand.matrix.to_3x3()
    aim_arm(upper, forearm, hand, wrist, forearm.head - upper.head)
    place_rotation(hand, orientation)


def ground_shoes(joints, body, shoes):
    heights = shared_height(body, shoes)
    lowest = min(heights.values())
    for side, height in heights.items():
        # Leave flight and toe-off alone. Near contact, compensate for the
        # difference between the motion-capture footwear and the avatar's heels.
        contact = 1.0 - smooth_step(.008, .034, height - lowest)
        lift = (.002 - height) * contact
        if abs(lift) < .0002:
            continue
        thigh, shin, foot = (joints[side + suffix] for suffix in ('UpperLeg', 'LowerLeg', 'Foot'))
        orientation = foot.matrix.to_3x3()
        aim_arm(thigh, shin, foot, foot.head + UP * lift, shin.head - thigh.head, reach_slack=.0005)
        place_rotation(foot, orientation)


def shoe_indices(body):
    shoes = {i for polygon in body.data.polygons if polygon.material_index == 2 for i in polygon.vertices}
    left = {i for i in shoes if body.data.vertices[i].co.x < 0}
    return {'left': left, 'right': shoes - left}


def record(joints, body, shoes):
    return {'landmarks_m': {name: list(joints[name].head) for name in LANDMARKS},
            'sole_height_m': shared_height(body, shoes)}


def retarget(joints, source, reference, stride_progress, ratio):
    def position(name):
        return source[name][0]

    def direction(start, end):
        return position(end) - position(start)

    hips = joints['hips']
    hip_offset = (position('Hips') - stride_progress) * ratio
    hip_rotation = (source['Hips'][1] @ reference['Hips'][1].transposed()).to_quaternion()
    rest = hips.bone.matrix_local.to_3x3()
    hips_transform = Matrix.Identity(3).to_quaternion().slerp(hip_rotation, .84).to_matrix() @ rest
    place_rotation(hips, hips_transform, hips.bone.head_local + hip_offset)
    for target, original, amount in (('spine', 'Spine', .80), ('chest', 'Spine1', .72),
                                     ('neck', 'Neck1', .64), ('head', 'Head', .60)):
        if target in joints:
            transfer(joints[target], original, source, reference, amount)

    for side in SIDES:
        prefix = side.capitalize()
        upper, forearm, hand, middle = (joints[side + suffix] for suffix in
                                       ('UpperArm', 'LowerArm', 'Hand', 'MiddleProximal'))
        thigh, shin, foot, toes = (joints[side + suffix] for suffix in ('UpperLeg', 'LowerLeg', 'Foot', 'Toes'))
        for bone, mapped in ((thigh, 'UpLeg'), (shin, 'Leg'), (foot, 'Foot'), (toes, 'ToeBase'),
                             (joints[side + 'Shoulder'], 'Shoulder'), (upper, 'Arm'),
                             (forearm, 'ForeArm'), (hand, 'Hand')):
            transfer(bone, prefix + mapped, source, reference)

        # Match the measured hip-knee-ankle and shoulder-elbow-wrist lines.
        # Keep twist from the corresponding mocap orientation.
        for bone, child, a, b in ((thigh, shin, 'UpLeg', 'Leg'), (shin, foot, 'Leg', 'Foot'),
                                  (upper, forearm, 'Arm', 'ForeArm'), (forearm, hand, 'ForeArm', 'Hand'),
                                  (hand, middle, 'Hand', 'FingerBase')):
            segment = direction(prefix + a, prefix + b)
            if segment.length > 1e-5:
                aim(bone, child, segment)

        # Shoe bind pose has a raised heel. Apply capture's foot pitch relative
        # to the source sole pitch to preserve Victoria's shoe geometry.
        foot_delta = (source[prefix + 'Foot'][1] @ reference[prefix + 'Foot'][1].transposed())
        aim(foot, toes, foot_delta @ rest_direction(foot, toes))
        keep_sleeves_clear(joints, side, upper, forearm, hand)


def configure_preview(scene):
    scene.render.engine = 'BLENDER_WORKBENCH'
    scene.render.resolution_x = 384
    scene.render.resolution_y = 512
    scene.render.resolution_percentage = 100
    shading = scene.display.shading
    shading.light = 'STUDIO'
    shading.color_type = 'TEXTURE'
    shading.show_shadows = True
    shading.show_cavity = True
    shading.background_type = 'WORLD'
    if not scene.world:
        scene.world = bpy.data.worlds.new('Walking Preview')
    scene.world.color = (.20, .22, .26)
    camera = bpy.data.objects.new('Walking Preview', bpy.data.cameras.new('Walking Preview'))
    camera.data.type = 'ORTHO'
    camera.data.ortho_scale = 2.11
    scene.collection.objects.link(camera)
    scene.camera = camera
    return camera


def render_preview(scene, output, views):
    camera = configure_preview(scene)
    aim_point = Vector((0, 0, .83))
    for label, location in views:
        camera.location = location
        camera.rotation_euler = (aim_point - camera.location).to_track_quat('-Z', 'Y').to_euler()
        for frame in sorted({1 + (scene.frame_end - 1) * i // 8 for i in range(8)}):
            scene.frame_set(frame)
            scene.render.filepath = str(output / f'Walk-{label}-{frame:02}.png')
            bpy.ops.render.render(write_still=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('avatar', type=lambda path: Path(path).resolve())
    parser.add_argument('capture', type=lambda path: Path(path).resolve())
    parser.add_argument('output', type=lambda path: Path(path).resolve())
    parser.add_argument('--source-frames', type=int, nargs=2, metavar=('FIRST', 'LAST'))
    parser.add_argument('--inspect', action='store_true')
    parser.add_argument('--preview', action='store_true')
    args = parser.parse_args(sys.argv[sys.argv.index('--') + 1:])
    args.output.mkdir(parents=True, exist_ok=True)
    capture = Capture(args.capture)
    source_samples = [capture.world_samples(row) for row in capture.rows]
    if args.source_frames:
        first, last = args.source_frames
        start = source_samples[first]
        forward = axes_for_cycle(start, source_samples[last]).transposed() @ FORWARD
        strike = max(('Left', 'Right'), key=lambda side: start[side + 'Foot'].translation.dot(forward))
    else:
        _, first, last, strike = find_cycle(capture, source_samples)
    print(f'{args.capture.stem}: frames {first}-{last}, {strike} strike', flush=True)
    if args.inspect:
        return

    rig, meshes, humanoid = load_avatar(args.avatar, args.output)
    joints = {part: rig.pose.bones[name] for part, name in humanoid.items()}
    body = next(mesh for mesh in meshes if mesh.name == 'Body')
    shoes = shoe_indices(body)
    count = round((last - first) * capture.interval * FPS)
    axes = axes_for_cycle(source_samples[first], source_samples[last])
    reference = {name: (CAPTURE_AXES @ matrix.translation, CAPTURE_AXES @ matrix.to_3x3())
                 for name, matrix in source_samples[0].items()}
    poses = [retime(source_samples, first, last, count, i, axes) for i in range(count + 1)]
    initial = poses[0]['Hips'][0].copy()
    stride = poses[-1]['Hips'][0] - initial
    stride.z = 0
    close_cycle(poses, stride)
    length = .5 * sum(rest_direction(joints[side + a], joints[side + b]).length
                      for side in SIDES for a, b in (('UpperLeg', 'LowerLeg'), ('LowerLeg', 'Foot')))
    source_length = sum(capture.joints[name][1].length for name in ('LeftLeg', 'LeftFoot', 'RightLeg', 'RightFoot')) * .5
    ratio = length / source_length
    records = []
    scene = bpy.context.scene
    scene.render.fps = FPS
    scene.frame_start, scene.frame_end = 1, count + 1
    ground = []
    for i, pose in enumerate(poses):
        reset(rig)
        retarget(joints, pose, reference, initial + stride * i / count, ratio)
        ground.append(min(shared_height(body, shoes).values()))
    floor = sorted(ground)[len(ground) // 2]
    previous = {}
    for i, pose in enumerate(poses):
        reset(rig)
        progress = initial + stride * i / count + UP * floor / ratio
        retarget(joints, pose, reference, progress, ratio)
        ground_shoes(joints, body, shoes)
        for bone in rig.pose.bones:
            bone.rotation_mode = 'QUATERNION'
            rotation = bone.rotation_quaternion.copy()
            if bone.name in previous and rotation.dot(previous[bone.name]) < 0.0:
                rotation.negate()
            bone.rotation_quaternion = rotation
            previous[bone.name] = rotation
            for property_name in ('location', 'rotation_quaternion', 'scale'):
                bone.keyframe_insert(property_name, frame=i + 1, group=bone.name)
        records.append(record(joints, body, shoes))
    rig.animation_data.action.name = 'NaturalWalk'
    export_fbx(rig, [], args.output / 'NaturalWalk.fbx', True)
    report = {'fps': FPS, 'start_frame': 1, 'end_frame': count + 1, 'source': args.capture.name,
              'source_first_sample': first, 'source_last_sample': last, 'first_strike': strike.lower(),
              'stride_m': stride.length * ratio, 'samples': records}
    (args.output / 'walk.json').write_text(json.dumps(report, indent=2), encoding='utf-8')
    if args.preview:
        render_preview(scene, args.output, (('Side', (4, .0, .93)), ('Front', (.0, 4, .93))))
        scene.frame_set(1)
        bpy.ops.wm.save_as_mainfile(filepath=str(args.output / 'NaturalWalk.blend'))


if __name__ == '__main__':
    main()
