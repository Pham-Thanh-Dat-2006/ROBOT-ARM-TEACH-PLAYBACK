"""Repackage extracted Fusion archives without changing original files."""
import json
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'isaac_robot' / 'fusion_sources'


def pack_folder(source, target):
    with ZipFile(target, 'w', ZIP_DEFLATED) as archive:
        for path in sorted(source.rglob('*')):
            if path.is_file():
                archive.write(path, path.relative_to(source).as_posix())
    with ZipFile(target) as archive:
        assert archive.testzip() is None


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    inventory = []
    for name in ['tay moi', 'gripper']:
        source = ROOT / name
        manifest = json.loads((source / 'Manifest.json').read_text())
        target = OUT / (name.replace(' ', '_') + '.f3z')
        # F3Z contains F3D archives, not their extracted directories.
        with ZipFile(target, 'w', ZIP_DEFLATED) as archive:
            for path in source.glob('*.json'):
                archive.write(path, path.name)
            for folder in sorted(source.iterdir()):
                if folder.is_dir() and (folder / 'Manifest.dat').exists():
                    temp = OUT / (folder.name + '.f3d')
                    pack_folder(folder, temp)
                    archive.write(temp, temp.name)
        with ZipFile(target) as archive:
            assert manifest['root'] in archive.namelist()
            assert archive.testzip() is None
        inventory.append({'source': name, 'archive': target.name, 'root': manifest['root']})
    base = ROOT / 'Complete Robotic Arm Assembly (with Dual Manipulator+140mm Shank)'
    pack_folder(base, OUT / 'base_assembly.f3d')
    (OUT / 'inventory.json').write_text(json.dumps(inventory, indent=2), encoding='utf-8')
    print('Created:', OUT)
    print('ZIP integrity checked; opening in Autodesk Fusion still needs verification.')


if __name__ == '__main__':
    main()
