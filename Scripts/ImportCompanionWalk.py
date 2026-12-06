"""Import the walk action without reimporting the companion rig or bed clips."""

import json
from pathlib import Path
import sys

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
from ImportCompanionMotion import DESTINATION, RIG, SOURCE, import_clip, load, read_pose_landmarks, save


def main():
    mesh = load(f'{DESTINATION}/{RIG}', unreal.SkeletalMesh)
    skeleton = mesh.get_editor_property('skeleton')
    manifest = json.loads((SOURCE / 'walk.json').read_text(encoding='utf-8'))
    clip, timing = import_clip('NaturalWalk', skeleton, manifest['start_frame'], manifest['end_frame'], manifest['fps'])
    samples = [read_pose_landmarks(clip, mesh, frame)[0] for frame in range(timing['sampled_keys'])]
    save(clip)
    report = {'asset': clip.get_path_name(), 'skeleton': skeleton.get_path_name(), 'timing': timing,
              'stride_m': manifest['stride_m'], 'landmarks_cm': samples}
    (SOURCE / 'walk-import-report.json').write_text(json.dumps(report, indent=2), encoding='utf-8')
    unreal.log(f'Imported {clip.get_path_name()} at {timing["last_seconds"]:.3f} s / {manifest["stride_m"]:.3f} m')


if __name__ == '__main__':
    main()
