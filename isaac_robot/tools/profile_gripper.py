"""Recover this gripper's four-bar graph from coincident CAD bores, not body indices."""
import argparse
import json
from pathlib import Path
import numpy as np


def bores(body,minimum=1.9,maximum=2.2):
    result=[]
    for surface in body['surfaces']:
        if surface['kind']!='cylinder' or abs(surface['axis'][0])<0.9999:
            continue
        if not minimum<=surface['radius_mm']<=maximum:
            continue
        yz=np.array(surface['origin_mm'][1:])
        if not any(np.linalg.norm(yz-point)<0.025 for point in result):
            result.append(yz)
    return result


def shared(first,second):
    matches=[]
    for a in bores(first):
        for b in bores(second):
            if np.linalg.norm(a-b)<0.03:
                point=(a+b)/2
                if not any(np.linalg.norm(point-p)<0.03 for p in matches):matches.append(point)
    if len(matches)!=1:
        raise ValueError('Expected exactly one common bore: '+first['id']+' / '+second['id'])
    return matches[0]


def profile(cad_path):
    cad=json.loads(cad_path.read_text());bodies=cad['bodies']
    def one(name):
        found=[i for i,b in enumerate(bodies) if b['name']==name]
        if len(found)!=1:raise ValueError('Expected one '+name)
        return found[0]
    roles={'servo':one('servo'),'mount':one('de gripper'),'pinion':one('banh rang'),
           'lever_lower':one('truc truyen gripper'),'lever_upper':one('banh_rang_goc')}
    fingers=[i for i,b in enumerate(bodies) if b['name']=='ngon_grip']
    followers=[i for i,b in enumerate(bodies) if b['name']=='don_cao_gripper']
    if len(fingers)!=2 or len(followers)!=2 or len(bodies)!=9:
        raise ValueError('This profiler expects the supplied 9-component gripper topology.')
    points={}
    for side in ['lower','upper']:
        lever=bodies[roles['lever_'+side]]
        points['lever_'+side]=shared(lever,bodies[roles['mount']]).tolist()
        matches=[]
        for i in fingers:
            try:matches.append((i,shared(lever,bodies[i])))
            except ValueError:pass
        if len(matches)!=1:raise ValueError('Cannot identify '+side+' finger.')
        index,point=matches[0];roles['finger_'+side]=index
        points['finger_'+side]=point.tolist()
    for index in followers:
        fixed=shared(bodies[index],bodies[roles['mount']])
        side='lower' if fixed[1]<np.mean([points['lever_lower'][1],points['lever_upper'][1]]) else 'upper'
        roles['follower_'+side]=index
        points['follower_'+side]=fixed.tolist()
        points['return_'+side]=shared(bodies[index],bodies[roles['finger_'+side]]).tolist()
    if len(set(roles.values()))!=9:raise ValueError('CAD role matching is not one-to-one.')
    pinion=bores(bodies[roles['pinion']],2.45,2.55)
    if len(pinion)!=1:raise ValueError('Cannot identify pinion bore.')
    points['pinion']=pinion[0].tolist()
    holes=[s['origin_mm'] for s in bodies[roles['mount']]['surfaces'] if
           s['kind']=='cylinder' and abs(s['axis'][1])>.9999 and abs(s['radius_mm']-.75)<.01]
    holes=np.unique(np.round(holes,6),axis=0)
    if len(holes)!=3:raise ValueError('Expected the 3-hole wrist mounting face.')
    mount=holes.mean(axis=0)
    lower=bodies[roles['finger_lower']];upper=bodies[roles['finger_upper']]
    reference_x=np.mean([np.mean([b['bounds_m'][0][0],b['bounds_m'][1][0]])*1000 for b in [lower,upper]])
    tip_y=min(lower['bounds_m'][1][1],upper['bounds_m'][1][1])*1000
    contact_y=tip_y-8
    def inside_z(body,side):
        values=[]
        for s in body['surfaces']:
            if s['kind']!='plane' or abs(s['normal'][2])<.995:continue
            origin=np.array(s['origin_mm']);normal=np.array(s['normal'])
            values.append(origin[2]-(normal[0]*(reference_x-origin[0])+normal[1]*(contact_y-origin[1]))/normal[2])
        return max(values) if side=='lower' else min(values)
    bottom=inside_z(lower,'lower');top=inside_z(upper,'upper')
    if not 0<=top-bottom<10:raise ValueError('Implausible closed jaw gap in CAD.')
    result={'source':cad['source'],'cad_directory':str(cad_path.parent.name),'roles':roles,
            'mount_mm':mount.tolist(),'reference_x_mm':float(reference_x),'pivots_yz_mm':points,
            'tool_center_mm':[float(reference_x),float(contact_y),float((bottom+top)/2)],
            'closed_jaw_gap_mm':float(top-bottom),'finger_tip_y_mm':float(tip_y),
            'open_rad':-.65,'closed_rad':0,'pinion_ratio':-15.5/10.5,
            'note':'Joint bores recovered from STEP. Limits/drive gains remain simulation settings.'}
    for side in ['lower','upper']:
        result['lever_'+side+'_length_mm']=float(np.linalg.norm(np.array(points['finger_'+side])-points['lever_'+side]))
    return result


if __name__=='__main__':
    root=Path(__file__).resolve().parents[1]
    parser=argparse.ArgumentParser()
    parser.add_argument('--cad',type=Path,default=root/'cad/gripper_new/cad.json')
    parser.add_argument('--output',type=Path,default=root/'gripper_profile.json')
    args=parser.parse_args();result=profile(args.cad)
    args.output.write_text(json.dumps(result,indent=2))
    print('Matched CAD roles:',result['roles'])
    print('Tool center mm:',result['tool_center_mm'],'closed gap mm:',result['closed_jaw_gap_mm'])
