"""Partition the supplied one-solid NEMA model at its measured front boss plane."""
import json
from pathlib import Path
import numpy as np
from OCP.BRep import BRep_Builder
from OCP.BRepTools import BRepTools
from OCP.BRepAlgoAPI import BRepAlgoAPI_Common
from OCP.BRepPrimAPI import BRepPrimAPI_MakeBox
from OCP.TopoDS import TopoDS_Shape
from OCP.gp import gp_Pnt
from read_step import read, mesh_shape, xyz


def main():
    root=Path(__file__).resolve().parents[1]
    raw=root/'cad/stepper_raw';out=root/'cad/stepper';out.mkdir(parents=True,exist_ok=True)
    original=read(root.parent/'NEMA 17 Motor.step',raw)
    if len(original['bodies'])!=1:
        raise ValueError('Expected the supplied single-solid motor; inspect a different CAD model first.')
    body=original['bodies'][0]
    if not any(s['kind']=='plane' and abs(s['origin_mm'][1]-22)<1e-6 and
               abs(s['normal'][1])>.99 for s in body['surfaces']):
        raise ValueError('Missing measured Y=22 mm front boss face.')
    shape=TopoDS_Shape()
    BRepTools.Read_s(shape,str(raw/'body_0.brep'),BRep_Builder())
    boxes=[BRepPrimAPI_MakeBox(gp_Pnt(-100,-100,-100),200,122,200).Shape(),
           BRepPrimAPI_MakeBox(gp_Pnt(-100,22,-100),200,100,200).Shape()]
    result={'units':'m','source':'NEMA 17 Motor.step','bodies':[],'partition_plane_mm':22}
    for index,(box,name) in enumerate(zip(boxes,['NEMA 17 housing','NEMA 17 output shaft'])):
        operation=BRepAlgoAPI_Common(shape,box)
        if not operation.IsDone():raise RuntimeError('Motor B-rep partition failed.')
        part=operation.Shape()
        vertices,indices,surfaces,props=mesh_shape(part)
        body_id='body_'+str(index)
        BRepTools.Write_s(part,str(out/(body_id+'.brep')))
        np.savez_compressed(out/(body_id+'.npz'),vertices=vertices,indices=np.array(indices,dtype=np.int32))
        result['bodies'].append({'id':body_id,'name':name,'path':'/'+name,'mesh':body_id+'.npz',
            'bounds_m':[vertices.min(axis=0).tolist(),vertices.max(axis=0).tolist()],
            'volume_m3':abs(props.Mass())*1e-9,'center_m':(np.array(xyz(props.CentreOfMass()))*.001).tolist(),
            'surfaces':surfaces})
    volume=sum(b['volume_m3'] for b in result['bodies'])
    if abs(volume-body['volume_m3'])>body['volume_m3']*1e-7:
        raise ValueError('Motor partition did not preserve solid volume.')
    (out/'cad.json').write_text(json.dumps(result,indent=2))
    print('Motor housing/shaft separated; original B-rep volume preserved.')


if __name__=='__main__':main()
