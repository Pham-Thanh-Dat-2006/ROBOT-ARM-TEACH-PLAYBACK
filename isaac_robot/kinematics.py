"""Forward kinematics from the CAD joint frames; optional SciPy IK for the test sequence."""
import numpy as np


def rotation_about(pivot, axis, angle):
    axis=np.asarray(axis,dtype=float)
    x,y,z=axis
    skew=np.array([[0,-z,y],[z,0,-x],[-y,x,0]])
    rotation=np.eye(3)+np.sin(angle)*skew+(1-np.cos(angle))*(skew@skew)
    matrix=np.eye(4)
    matrix[:3,:3]=rotation
    matrix[:3,3]=np.asarray(pivot)-rotation@np.asarray(pivot)
    return matrix


def transforms(rig, positions):
    result={rig['base']:np.eye(4)}
    remaining=rig['joints'][:]
    while remaining:
        progress=False
        for spec in remaining[:]:
            if spec['parent'] not in result:
                continue
            angle=positions.get(spec['name'],0)
            delta=rotation_about(spec['pivot_m'],spec['axis_world'],angle)
            result[spec['child']]=result[spec['parent']]@delta
            remaining.remove(spec)
            progress=True
        if not progress:
            raise ValueError('Cannot traverse joint tree.')
    return result


def tool_pose(rig, positions):
    transform=transforms(rig,positions)[rig['tool_link']]
    center=(transform@np.r_[rig['tool_center_m'],1])[:3]
    direction=transform[:3,:3]@rig['tool_axis_world']
    return center,direction


def make_demo(rig):
    from scipy.optimize import least_squares
    names=['base_yaw','shoulder','elbow','wrist_pitch','wrist_roll']
    specs={j['name']:j for j in rig['joints']}
    bounds=([specs[n]['lower'] for n in names],[specs[n]['upper'] for n in names])
    previous=np.zeros(5)

    def solve(point):
        nonlocal previous
        def error(q):
            center,direction=tool_pose(rig,dict(zip(names,q)))
            return np.r_[(center-point)*8, (direction-[0,0,-1])*0.5,q[-1]*0.05]
        solution=least_squares(error,previous,bounds=bounds,xtol=1e-12,gtol=1e-12,ftol=1e-12,max_nfev=1000)
        previous=solution.x
        center,direction=tool_pose(rig,dict(zip(names,previous)))
        if np.linalg.norm(center-point)>0.002 or np.linalg.norm(direction-[0,0,-1])>0.05:
            raise ValueError('Test target is outside the verified IK workspace: '+str(point))
        return dict(zip(names,previous.tolist()))

    pick=np.array(rig['workpiece_position_m'],dtype=float)
    pick[2]=rig.get('grasp_height_m',0.022)
    place=pick.copy();place[:2]=[0.10,-0.15]
    waypoints=[]
    def add(duration,pose,grip):
        waypoints.append({'duration':duration,'positions':dict(pose,gripper=grip)})
    above=solve(pick+[0,0,0.06]);down=solve(pick);up=solve(pick+[0,0,0.06])
    above_place=solve(place+[0,0,0.06]);down_place=solve(place)
    opening=rig.get('gripper_control',{}).get('open_rad',-.5)
    closing=rig.get('gripper_control',{}).get('closed_rad',0)
    add(3,dict(zip(names,[0]*5)),opening)
    add(5,above,opening)
    add(4,down,opening)
    add(3,down,closing)
    add(4,up,closing)
    add(5,above_place,closing)
    add(4,down_place,closing)
    add(3,down_place,opening)
    add(4,above_place,opening)
    return {'waypoints':waypoints,'pick_center_m':pick.tolist(),'place_center_m':place.tolist()}


if __name__=='__main__':
    import json
    from pathlib import Path
    root=Path(__file__).resolve().parent
    rig=json.loads((root/'rig.json').read_text())
    plan=make_demo(rig)
    (root/'demo_plan.json').write_text(json.dumps(plan,indent=2))
    print('Generated',len(plan['waypoints']),'IK waypoints for the physical grasp test.')
