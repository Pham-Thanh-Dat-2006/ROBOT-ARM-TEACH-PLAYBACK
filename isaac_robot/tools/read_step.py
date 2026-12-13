"""Read CAD instances, surfaces and meshes using Open CASCADE (millimeters → meters)."""
import json
from pathlib import Path
import numpy as np
from OCP.STEPCAFControl import STEPCAFControl_Reader
from OCP.TDocStd import TDocStd_Document
from OCP.TCollection import TCollection_ExtendedString
from OCP.TDataStd import TDataStd_Name
from OCP.TDF import TDF_Label
from OCP.collections import Sequence_TDF_Label as TDF_LabelSequence
from OCP.XCAFDoc import XCAFDoc_DocumentTool, XCAFDoc_ShapeTool
from OCP.BRepMesh import BRepMesh_IncrementalMesh
from OCP.BRep import BRep_Tool
from OCP.BRepTools import BRepTools
from OCP.BRepAdaptor import BRepAdaptor_Surface
from OCP.BRepGProp import BRepGProp
from OCP.GProp import GProp_GProps
from OCP.TopExp import TopExp_Explorer
from OCP.TopAbs import TopAbs_FACE, TopAbs_REVERSED
from OCP.TopoDS import TopoDS
from OCP.TopLoc import TopLoc_Location
from OCP.GeomAbs import GeomAbs_Cylinder, GeomAbs_Plane


def name(label):
    attribute = TDataStd_Name()
    if label.FindAttribute(TDataStd_Name.GetID_s(), attribute):
        return attribute.Get().ToExtString()
    return 'unnamed'


def xyz(point):
    return [point.X(), point.Y(), point.Z()]


def mesh_shape(shape):
    BRepMesh_IncrementalMesh(shape, 0.12, False, 0.25, True)
    vertices, indices, surfaces = [], [], []
    explorer = TopExp_Explorer(shape, TopAbs_FACE)
    while explorer.More():
        face = TopoDS.Face(explorer.Current())
        surf = BRepAdaptor_Surface(face)
        kind = surf.GetType()
        if kind == GeomAbs_Cylinder:
            cylinder = surf.Cylinder()
            surfaces.append({'kind': 'cylinder', 'origin_mm': xyz(cylinder.Location()),
                             'axis': xyz(cylinder.Axis().Direction()), 'radius_mm': cylinder.Radius()})
        elif kind == GeomAbs_Plane:
            plane = surf.Plane()
            surfaces.append({'kind': 'plane', 'origin_mm': xyz(plane.Location()),
                             'normal': xyz(plane.Axis().Direction())})
        location = TopLoc_Location()
        poly = BRep_Tool.Triangulation_s(face, location)
        if poly:
            transform = location.Transformation()
            offset = len(vertices)
            vertices.extend([xyz(poly.Node(i).Transformed(transform)) for i in range(1, poly.NbNodes()+1)])
            reverse = face.Orientation() == TopAbs_REVERSED
            for i in range(1, poly.NbTriangles()+1):
                a, b, c = poly.Triangle(i).Get()
                indices.extend([offset+a-1, offset+(c if reverse else b)-1, offset+(b if reverse else c)-1])
        explorer.Next()
    props = GProp_GProps()
    BRepGProp.VolumeProperties_s(shape, props)
    return np.array(vertices, dtype=float)*0.001, indices, surfaces, props


def read(source, output):
    output.mkdir(parents=True, exist_ok=True)
    document = TDocStd_Document(TCollection_ExtendedString('robot'))
    reader = STEPCAFControl_Reader()
    reader.SetNameMode(True)
    reader.SetColorMode(True)
    if int(reader.ReadFile(str(source))) != 1 or not reader.Transfer(document):
        raise RuntimeError('Failed to read STEP: ' + str(source))
    tool = XCAFDoc_DocumentTool.ShapeTool_s(document.Main())
    roots = TDF_LabelSequence()
    tool.GetFreeShapes(roots)
    bodies = []

    def visit(label, parent_location, path):
        location = parent_location.Multiplied(XCAFDoc_ShapeTool.GetLocation_s(label))
        referred = TDF_Label()
        definition = label
        if XCAFDoc_ShapeTool.IsReference_s(label):
            XCAFDoc_ShapeTool.GetReferredShape_s(label, referred)
            definition = referred
        part_name = name(definition)
        current = path + '/' + part_name
        if XCAFDoc_ShapeTool.IsAssembly_s(definition):
            children = TDF_LabelSequence()
            XCAFDoc_ShapeTool.GetComponents_s(definition, children, False)
            for i in range(1, children.Length()+1):
                visit(children.Value(i), location, current + ':' + str(i))
        else:
            shape = XCAFDoc_ShapeTool.GetShape_s(definition)
            # GetShape(definition) can carry its own location. Compose it once.
            shape = shape.Located(location.Multiplied(shape.Location()))
            vertices, indices, surfaces, props = mesh_shape(shape)
            if not len(vertices):
                return
            body_id = 'body_' + str(len(bodies))
            BRepTools.Write_s(shape,str(output/(body_id+'.brep')))
            np.savez_compressed(output/(body_id+'.npz'), vertices=vertices, indices=np.array(indices, dtype=np.int32))
            bounds = np.array([vertices.min(axis=0), vertices.max(axis=0)])
            record = {'id': body_id, 'name': part_name, 'path': current, 'mesh': body_id+'.npz',
                      'bounds_m': bounds.tolist(), 'volume_m3': abs(props.Mass())*1e-9,
                      'center_m': (np.array(xyz(props.CentreOfMass()))*0.001).tolist(), 'surfaces': surfaces}
            bodies.append(record)
            print(body_id, part_name, 'bbox mm:', np.round(bounds*1000, 2).tolist(), flush=True)

    for i in range(1, roots.Length()+1):
        visit(roots.Value(i), TopLoc_Location(), '')
    data = {'units': 'm', 'source': source.name, 'bodies': bodies}
    (output/'cad.json').write_text(json.dumps(data, ensure_ascii=False, indent=2))
    return data


if __name__ == '__main__':
    root = Path(__file__).resolve().parents[2]
    gripper_source=('gripper_new.step','gripper_new') if (root/'gripper_new.step').is_file() else ('gripper.step','gripper')
    for filename, short in [('Complete Robotic Arm Assembly (with Dual Manipulator+140mm Shank).step', 'base'),
                            ('tay moi.step', 'arm'), gripper_source]:
        print('\nSOURCE:', filename, flush=True)
        read(root/filename, root/'isaac_robot'/'cad'/short)
