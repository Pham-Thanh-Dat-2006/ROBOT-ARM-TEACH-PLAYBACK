"""Preserve and migrate recordings only when the motor update keeps the kinematic frames."""
import hashlib
import json
import shutil
from pathlib import Path


def main():
    root=Path(__file__).resolve().parents[1]
    old=json.loads((root/'backups/rig_before_stepper.json').read_text())
    new=json.loads((root/'rig.json').read_text())
    for key in ['joints','loop_joints','couplings','tool_center_m','tool_axis_world',
                'workpiece_position_m','workpiece_size_m']:
        if old.get(key)!=new.get(key):
            raise ValueError('Cannot migrate recordings: changed '+key)
    old_hash=hashlib.sha256((root/'backups/robot_scene_before_stepper.usda').read_bytes()).hexdigest()
    new_hash=hashlib.sha256((root/'robot_scene.usda').read_bytes()).hexdigest()
    if old_hash==new_hash:raise ValueError('New motor scene has not been built yet.')
    backups=root/'backups/recordings_before_stepper';backups.mkdir(exist_ok=True)
    migrated=[]
    for path in (root/'recordings').glob('*.json'):
        data=json.loads(path.read_text())
        if data.get('scene_sha256')!=old_hash:continue
        backup=backups/path.name
        if not backup.exists():shutil.copyfile(path,backup)
        data['scene_sha256']=new_hash
        data['motor_update']={'previous_scene_sha256':old_hash,
            'kinematic_frames_unchanged':True,'note':'Coaxial motor CAD added; dynamics must be rechecked.'}
        path.write_text(json.dumps(data,indent=2,allow_nan=False))
        migrated.append(path.name)
    (root/'recording_migration.json').write_text(json.dumps({'recordings':migrated,
        'old_scene_sha256':old_hash,'new_scene_sha256':new_hash,'kinematic_frames_unchanged':True},indent=2))
    print('Preserved originals and migrated:',migrated)


if __name__=='__main__':main()
