"""Run with Isaac Sim's python.sh. Requires a reviewed rig.json and Fusion export."""
import argparse
import json
import math
from pathlib import Path
from model import validate


def build(rig_path, output):
    rig = json.loads(rig_path.read_text())
    assembly_path = rig_path.parent / rig['assembly']
    assembly = json.loads(assembly_path.read_text())
    validate(rig, assembly)
    # Start Kit only AFTER checking the CAD inputs.
    from isaacsim import SimulationApp
    app = SimulationApp({'headless': True})
    try:
        from pxr import Usd, UsdGeom, UsdPhysics, PhysxSchema, Gf
        output.parent.mkdir(parents=True, exist_ok=True)
        stage = Usd.Stage.CreateNew(str(output))
        world = UsdGeom.Xform.Define(stage, '/World')
        stage.SetDefaultPrim(world.GetPrim())
        UsdGeom.SetStageMetersPerUnit(stage, 1.0)
        UsdGeom.SetStageUpAxis(stage, UsdGeom.Tokens.z)
        stage.SetStartTimeCode(0)
        stage.SetEndTimeCode(10000000)
        stage.SetTimeCodesPerSecond(120)
        scene = UsdPhysics.Scene.Define(stage, '/World/Physics')
        scene.CreateGravityDirectionAttr(Gf.Vec3f(0, 0, -1))
        scene.CreateGravityMagnitudeAttr(9.81)
        UsdGeom.Xform.Define(stage, '/World/Robot')
        root = '/World/Robot'
        origins = {link['name']: Gf.Vec3d(*link['origin_m']) for link in rig['links']}
        body_map = {body['id']: body for body in assembly['bodies']}
        material = UsdPhysics.MaterialAPI.Apply(stage.DefinePrim('/World/ContactMaterial', 'Material'))
        material.CreateStaticFrictionAttr(1.0)
        material.CreateDynamicFrictionAttr(0.8)
        material.CreateRestitutionAttr(0.0)
        from pxr import UsdShade

        def contact(prim):
            UsdPhysics.CollisionAPI.Apply(prim)
            UsdShade.MaterialBindingAPI.Apply(prim).Bind(
                UsdShade.Material(material.GetPrim()), materialPurpose='physics')

        for link in rig['links']:
            path = root + '/' + link['name']
            xform = UsdGeom.Xform.Define(stage, path)
            xform.AddTranslateOp().Set(origins[link['name']])
            UsdPhysics.RigidBodyAPI.Apply(xform.GetPrim())
            UsdPhysics.MassAPI.Apply(xform.GetPrim()).CreateMassAttr(link['mass_kg'])
            for body_id in link['bodies']:
                data = json.loads((assembly_path.parent / body_map[body_id]['mesh']).read_text())
                mesh = UsdGeom.Mesh.Define(stage, path + '/' + body_id)
                mesh.CreatePointsAttr([Gf.Vec3f(*(Gf.Vec3d(*v)-origins[link['name']])) for v in data['vertices']])
                mesh.CreateFaceVertexCountsAttr([3] * (len(data['indices'])//3))
                mesh.CreateFaceVertexIndicesAttr(data['indices'])
                mesh.CreateSubdivisionSchemeAttr('none')
                source_name = body_map[body_id].get('source_body','').lower()
                color = (0.1,0.12,0.15) if 'servo' in source_name or 'motor' in source_name else (0.65,0.35,0.14)
                if 'tay ' in source_name or 'grip' in source_name:
                    color=(0.48,0.5,0.53)
                mesh.CreateDisplayColorAttr([Gf.Vec3f(*color)])
                contact(mesh.GetPrim())
                UsdPhysics.MeshCollisionAPI.Apply(mesh.GetPrim()).CreateApproximationAttr('convexDecomposition')
        anchor = UsdPhysics.FixedJoint.Define(stage, root + '/anchor')
        anchor.CreateBody1Rel().SetTargets([root + '/' + rig['base']])
        anchor.CreateLocalPos0Attr(Gf.Vec3f(*origins[rig['base']]))
        UsdPhysics.ArticulationRootAPI.Apply(anchor.GetPrim())
        PhysxSchema.PhysxArticulationAPI.Apply(anchor.GetPrim()).CreateEnabledSelfCollisionsAttr(False)
        PhysxSchema.PhysxArticulationAPI.Apply(anchor.GetPrim()).CreateSolverPositionIterationCountAttr(32)
        PhysxSchema.PhysxArticulationAPI.Apply(anchor.GetPrim()).CreateSolverVelocityIterationCountAttr(8)
        for spec in rig['joints'] + rig.get('loop_joints', []):
            cls = {'fixed': UsdPhysics.FixedJoint, 'revolute': UsdPhysics.RevoluteJoint,
                   'prismatic': UsdPhysics.PrismaticJoint}[spec['type']]
            joint = cls.Define(stage, root + '/' + spec['name'])
            if spec in rig.get('loop_joints', []):
                joint.CreateExcludeFromArticulationAttr(True)
            for i, name in enumerate([spec['parent'], spec['child']]):
                getattr(joint, f'CreateBody{i}Rel')().SetTargets([root + '/' + name])
                point = Gf.Vec3d(*spec['pivot_m']) - origins[name]
                getattr(joint, f'CreateLocalPos{i}Attr')(Gf.Vec3f(*point))
                rotation = Gf.Rotation(Gf.Vec3d(1, 0, 0), Gf.Vec3d(*spec['axis_world'])).GetQuat()
                getattr(joint, f'CreateLocalRot{i}Attr')(Gf.Quatf(rotation))
            if spec['type'] == 'fixed':
                continue
            angular = spec['type'] == 'revolute'
            joint.CreateAxisAttr('X')
            scale = 180/math.pi if angular else 1
            joint.CreateLowerLimitAttr(spec['lower'] * scale)
            joint.CreateUpperLimitAttr(spec['upper'] * scale)
            if spec.get('passive'):
                continue
            drive = UsdPhysics.DriveAPI.Apply(joint.GetPrim(), 'angular' if angular else 'linear')
            drive.CreateTypeAttr('force')
            drive.CreateStiffnessAttr(spec['stiffness'])
            drive.CreateDampingAttr(spec['damping'])
            drive.CreateMaxForceAttr(spec['max_force'])
            drive.CreateTargetPositionAttr(0)
        floor = UsdGeom.Cube.Define(stage, '/World/Floor')
        floor.CreateSizeAttr(1)
        floor.AddTranslateOp().Set(Gf.Vec3d(0, 0, -0.025))
        floor.AddScaleOp().Set(Gf.Vec3f(2, 2, 0.05))
        contact(floor.GetPrim())
        # Workpiece dimensions and pose are test-scene settings, not measured robot dimensions.
        cube = UsdGeom.Cube.Define(stage, '/World/Workpiece')
        cube.CreateSizeAttr(rig.get('workpiece_size_m', 0.025))
        cube.AddTranslateOp().Set(Gf.Vec3d(*rig.get('workpiece_position_m', [0.25, 0, 0.013])))
        cube.CreateDisplayColorAttr([Gf.Vec3f(0.1, 0.4, 0.9)])
        contact(cube.GetPrim())
        UsdPhysics.RigidBodyAPI.Apply(cube.GetPrim())
        UsdPhysics.MassAPI.Apply(cube.GetPrim()).CreateMassAttr(0.02)
        from pxr import UsdLux
        UsdLux.DomeLight.Define(stage, '/World/Light').CreateIntensityAttr(1000)
        camera = UsdGeom.Camera.Define(stage,'/World/Camera')
        view = Gf.Matrix4d().SetLookAt(Gf.Vec3d(0.65,-0.65,0.4),Gf.Vec3d(0,-0.14,0.15),Gf.Vec3d(0,0,1))
        camera.AddTransformOp().Set(view.GetInverse())
        camera.CreateClippingRangeAttr(Gf.Vec2f(0.001,100))
        camera.CreateFocalLengthAttr(32)
        stage.GetRootLayer().Save()
        print('Saved:', output)
    except Exception:
        import traceback
        traceback.print_exc()
        import sys
        sys.stderr.flush()
        raise
    finally:
        import sys
        app.close(exit_code=1 if sys.exc_info()[0] else 0)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--rig', type=Path, default=Path(__file__).with_name('rig.json'))
    parser.add_argument('--output', type=Path, default=Path(__file__).with_name('robot_scene.usda'))
    args = parser.parse_args()
    build(args.rig.resolve(), args.output.resolve())
