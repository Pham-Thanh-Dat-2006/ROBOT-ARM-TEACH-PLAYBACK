"""Run from Fusion > Utilities > Scripts and Add-Ins. No third party modules."""
import json
import traceback
from pathlib import Path
import adsk.core
import adsk.fusion


def items(collection):
    if not hasattr(collection, 'item'):
        return iter(collection)
    return (collection.item(i) for i in range(collection.count))


def run(context):
    app = adsk.core.Application.get()
    ui = app.userInterface
    try:
        design = adsk.fusion.Design.cast(app.activeProduct)
        if not design:
            raise RuntimeError('Open the assembled robot design first.')
        dialog = ui.createFolderDialog()
        dialog.title = 'Choose a NEW export folder (copy it to isaac_robot/exports afterwards)'
        if dialog.showDialog() != adsk.core.DialogResults.DialogOK:
            return
        out = Path(dialog.folder)
        if (out / 'assembly.json').exists():
            raise RuntimeError('assembly.json exists. Choose a new empty folder.')
        root = design.rootComponent
        result = {'version': 1, 'units': 'm', 'frame': 'Fusion root; original up direction',
                  'design': root.name, 'bodies': [], 'joints_raw': [], 'rigid_groups': [],
                  'grounded_occurrences': [], 'warnings': []}
        occurrences = [None] + list(items(root.allOccurrences))
        for occurrence in occurrences:
            component = occurrence.component if occurrence else root
            # Native component geometry + root-context occurrence transform avoids double transforms.
            transform = occurrence.transform2 if occurrence else adsk.core.Matrix3D.create()
            name = occurrence.fullPathName if occurrence else '__root__'
            if occurrence and occurrence.isGrounded:
                result['grounded_occurrences'].append(name)
            for body in items(component.bRepBodies):
                if not body.isSolid:
                    result['warnings'].append('Skipped non-solid body: ' + name + '/' + body.name)
                    continue
                calculator = body.meshManager.createMeshCalculator()
                calculator.surfaceTolerance = 0.01  # Fusion internal cm = 0.1 mm
                mesh = calculator.calculate()
                if not mesh:
                    raise RuntimeError('Cannot tessellate: ' + name + '/' + body.name)
                vertices = []
                for point in mesh.nodeCoordinates:
                    point.transformBy(transform)
                    vertices.append([point.x * 0.01, point.y * 0.01, point.z * 0.01])
                body_id = 'body_' + str(len(result['bodies']))
                filename = body_id + '.json'
                (out / filename).write_text(json.dumps({'vertices': vertices,
                    'indices': list(mesh.nodeIndices)}), encoding='utf-8')
                result['bodies'].append({'id': body_id, 'occurrence': name, 'body': body.name,
                    'mesh': filename, 'mass_kg': body.physicalProperties.mass,
                    'transform_cm': list(transform.asArray())})
            if component.meshBodies.count:
                result['warnings'].append('MeshBodies need separate conversion: ' + name)
        # Keep raw CAD metadata for review; never invent a joint axis or a limit.
        for kind in ['allJoints', 'allAsBuiltJoints']:
            collection = getattr(root, kind, None)
            if collection is None:
                result['warnings'].append('Fusion API missing ' + kind)
                continue
            for joint in items(collection):
                record = {'name': joint.name, 'collection': kind,
                    'type': joint.jointMotion.objectType,
                    'one': joint.occurrenceOne.fullPathName if joint.occurrenceOne else '__root__',
                    'two': joint.occurrenceTwo.fullPathName if joint.occurrenceTwo else '__root__'}
                for prop in ['geometryOneTransform', 'geometryTwoTransform', 'transform']:
                    matrix = getattr(joint, prop, None)
                    if matrix:
                        record[prop + '_cm'] = list(matrix.asArray())
                for prop in ['rotationAxisVector', 'slideDirectionVector']:
                    vector = getattr(joint.jointMotion, prop, None)
                    if vector:
                        record[prop] = [vector.x, vector.y, vector.z]
                for prop in ['rotationLimits', 'slideLimits']:
                    limits = getattr(joint.jointMotion, prop, None)
                    if limits:
                        record[prop] = {'min_enabled': limits.isMinimumValueEnabled,
                            'max_enabled': limits.isMaximumValueEnabled,
                            'min': limits.minimumValue, 'max': limits.maximumValue}
                result['joints_raw'].append(record)
        for group in items(root.allRigidGroups):
            result['rigid_groups'].append({'name': group.name,
                'occurrences': [occ.fullPathName for occ in items(group.occurrences)]})
        if not result['bodies']:
            raise RuntimeError('No solid bodies were exported.')
        options = design.exportManager.createSTEPExportOptions(str(out / 'assembly.step'), root)
        if not design.exportManager.execute(options):
            raise RuntimeError('STEP export failed.')
        (out / 'assembly.json').write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')
        ui.messageBox('Export complete: ' + str(out) + '\nBodies: ' + str(len(result['bodies']))
                      + '\nRaw joints: ' + str(len(result['joints_raw']))
                      + '\nJoint frames and rigid groups must be reviewed before simulation.')
    except Exception:
        ui.messageBox(traceback.format_exc())
