"""Write the joined CAD as exact B-rep STEP, preserving named rigid groups."""
import json
from pathlib import Path
import numpy as np
from OCP.BRep import BRep_Builder
from OCP.BRepTools import BRepTools
from OCP.BRepBuilderAPI import BRepBuilderAPI_Transform
from OCP.TopoDS import TopoDS_Shape
from OCP.TDocStd import TDocStd_Document
from OCP.TCollection import TCollection_ExtendedString
from OCP.TDataStd import TDataStd_Name
from OCP.XCAFDoc import XCAFDoc_DocumentTool
from OCP.TopLoc import TopLoc_Location
from OCP.gp import gp_Trsf
from OCP.STEPCAFControl import STEPCAFControl_Writer


def main():
    root=Path(__file__).resolve().parents[1]
    assembly=json.loads((root/'exports/assembly.json').read_text())
    doc=TDocStd_Document(TCollection_ExtendedString('assembled_robot'))
    tool=XCAFDoc_DocumentTool.ShapeTool_s(doc.Main())
    top=tool.NewShape()
    TDataStd_Name.Set_s(top,TCollection_ExtendedString('Assembled Robot Arm'))
    groups={}
    for body in assembly['bodies']:
        group=body['link']
        if group not in groups:
            groups[group]=tool.NewShape()
            TDataStd_Name.Set_s(groups[group],TCollection_ExtendedString(group))
            tool.AddComponent(top,groups[group],TopLoc_Location())
        shape=TopoDS_Shape()
        path=root/'cad'/body.get('source_directory',body['source'])/('body_'+str(body['source_index'])+'.brep')
        if not BRepTools.Read_s(shape,str(path),BRep_Builder()):
            raise RuntimeError('Cannot read CAD body: '+str(path))
        rotation=np.array(body['source_rotation'])
        translation=np.array(body['source_translation_m'])*1000
        values=np.column_stack((rotation,translation)).reshape(-1).tolist()
        transform=gp_Trsf()
        transform.SetValues(*values)
        shape=BRepBuilderAPI_Transform(shape,transform,True).Shape()
        part=tool.AddShape(shape,False)
        TDataStd_Name.Set_s(part,TCollection_ExtendedString(body['source_body']))
        tool.AddComponent(groups[group],part,TopLoc_Location())
    tool.UpdateAssemblies()
    writer=STEPCAFControl_Writer()
    writer.SetNameMode(True)
    if not writer.Transfer(doc):
        raise RuntimeError('STEP document transfer failed.')
    path=root/'robot_assembled.step'
    if int(writer.Write(str(path)))!=1:
        raise RuntimeError('STEP write failed.')
    print('Saved exact CAD assembly:',path)


if __name__=='__main__':
    main()
