"""Assemble the supplied CAD using measured axes and the selected gripper profile."""
import json
from pathlib import Path
import numpy as np
from scipy.spatial.transform import Rotation

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT/'exports'


def main():
    OUT.mkdir(exist_ok=True)
    grip_profile=json.loads((ROOT/'gripper_profile.json').read_text())
    part_names=['base','arm']
    if (ROOT/'cad/stepper/cad.json').is_file():part_names.append('stepper')
    cad = {key: json.loads((ROOT/'cad'/key/'cad.json').read_text()) for key in part_names}
    cad['gripper']=json.loads((ROOT/'cad'/grip_profile['cad_directory']/'cad.json').read_text())
    grip_roles=grip_profile['roles']
    bodies, links, joints, loops = [], [], [], []
    source_meshes = {}
    # Fixed socket bore is the base axis. Align the slightly eccentric exported rotating gear.
    base_offset = np.array([-39.524184, -41.094686, -85.5])*0.001
    gear_correction = np.array([39.524184-39.919, 41.094686-42.055, 0])*0.001
    # 27 mm hole spacing of chan_truc matches the rotating gear's 27 mm mounting pair.
    # A 4 mm spacer raises the bracket above the fixed socket rim.
    arm_offset = np.array([39.524184-99.9887, 41.094686-(-49.0054), 154.35-(-1.5)])*0.001+base_offset
    tool_axis = np.array([0, -0.287000, -0.957931])
    tool_axis /= np.linalg.norm(tool_axis)
    grip_rotation = np.column_stack(([1, 0, 0], tool_axis, np.cross([1, 0, 0], tool_axis)))
    grip_mount = np.array(grip_profile['mount_mm'])*0.001
    output_shaft = np.array([108.5887, -269.175, 52.192])*0.001+arm_offset
    # 4 mm horn/face adapter between wrist output and the gripper mounting plane.
    grip_offset = output_shaft+tool_axis*0.004-grip_rotation@grip_mount
    shoulder = np.array([102.939, -50, 43.825])*0.001+arm_offset
    home_rotation = Rotation.from_euler('x', -35, degrees=True).as_matrix()
    # Motor +Y shaft axis becomes world +Z. Cable connector faces the open side of the tripod.
    motor_rotation=np.array([[0,0,-1],[-1,0,0],[0,1,0]],dtype=float)
    motor_offset=np.array([0,0,0.0205])

    def home(point):
        return home_rotation@(np.asarray(point)-shoulder)+shoulder

    def transform(part, vertices):
        if part == 'base':
            return vertices+base_offset
        if part == 'arm':
            return vertices+arm_offset
        if part=='stepper':
            return vertices@motor_rotation.T+motor_offset
        return vertices@grip_rotation.T+grip_offset

    def add_link(name, specs, moving=False, mass=None):
        ids=[]
        volume=0
        for part, index in specs:
            body = cad[part]['bodies'][index]
            cad_directory=grip_profile['cad_directory'] if part=='gripper' else part
            data = np.load(ROOT/'cad'/cad_directory/body['mesh'])
            vertices = transform(part, data['vertices'])
            rotation={'gripper':grip_rotation,'stepper':motor_rotation}.get(part,np.eye(3)).copy()
            translation={'base':base_offset,'arm':arm_offset,'gripper':grip_offset,'stepper':motor_offset}[part].copy()
            if part == 'base' and index == 5:
                vertices += gear_correction
                translation+=gear_correction
            if part == 'base' and index == 6:
                correction=np.array([39.524184-39.4,41.094686-41.306,0])*0.001
                vertices += correction
                translation+=correction
            if moving:
                vertices = (vertices-shoulder)@home_rotation.T+shoulder
                rotation=home_rotation@rotation
                translation=home_rotation@(translation-shoulder)+shoulder
            body_id = f'{part}_{index}'
            (OUT/(body_id+'.json')).write_text(json.dumps({'vertices':vertices.tolist(),
                                                          'indices':data['indices'].tolist()}))
            bodies.append({'id':body_id, 'mesh':body_id+'.json', 'source':part,
                           'source_index':index,'source_body':body['name'], 'link':name,
                           'source_directory':grip_profile['cad_directory'] if part=='gripper' else part,
                           'source_rotation':rotation.tolist(),'source_translation_m':translation.tolist()})
            source_meshes[body_id]=(vertices,data['indices'])
            ids.append(body_id)
            volume+=body['volume_m3']
        points=np.concatenate([source_meshes[body_id][0] for body_id in ids])
        links.append({'name':name,'bodies':ids,'origin_m':points.mean(axis=0).tolist(),
                      'mass_kg':mass if mass is not None else max(0.003,volume*1240)})

    base_parts=[('base',i) for i in [0,1,2,3,4,6,7]]
    moving_base=[('base',5),('arm',0),('arm',1)]
    if 'stepper' in cad:
        base_parts.append(('stepper',0));moving_base.append(('stepper',1))
    base_mass=sum(cad[p]['bodies'][i]['volume_m3']*1240 for p,i in base_parts if p!='stepper')
    add_link('base',base_parts,mass=base_mass+(0.28 if 'stepper' in cad else 0))
    add_link('shoulder_mount',moving_base,mass=0.173 if 'stepper' in cad else 0.17)
    add_link('lower_arm',[('arm',2),('arm',3)],True,mass=0.11)
    add_link('upper_arm',[('arm',4),('arm',5)],True,mass=0.065)
    add_link('wrist',[('arm',6),('arm',7)],True,mass=0.055)
    add_link('gripper_mount',[('gripper',grip_roles['servo']),('gripper',grip_roles['mount'])],True)
    for name in ['pinion','lever_lower','lever_upper','follower_lower','follower_upper','finger_upper','finger_lower']:
        add_link(name,[('gripper',grip_roles[name])],True)

    def joint(name,parent,child,pivot,axis,limits=(-90,90),stiffness=80,damping=5,force=4,passive=False,loop=False):
        spec={'name':name,'type':'revolute','parent':parent,'child':child,'pivot_m':np.asarray(pivot).tolist(),
              'axis_world':np.asarray(axis).tolist(),'lower':float(np.deg2rad(limits[0])),
              'upper':float(np.deg2rad(limits[1])),'stiffness':stiffness,'damping':damping,
              'max_force':force,'passive':passive}
        (loops if loop else joints).append(spec)

    joint('base_yaw','base','shoulder_mount',np.array([39.524184,41.094686,146])*0.001+base_offset,[0,0,1],(-150,150))
    joint('shoulder','shoulder_mount','lower_arm',shoulder,[1,0,0],(-45,65))
    elbow = np.array([101.939,-129.07,157.603])*0.001+arm_offset
    joint('elbow','lower_arm','upper_arm',home(elbow),[1,0,0],(-80,85))
    wrist = np.array([103.939,-250.720,113.786])*0.001+arm_offset
    joint('wrist_pitch','upper_arm','wrist',home(wrist),[1,0,0],(-110,110),40,3,0.8)
    joint('wrist_roll','wrist','gripper_mount',home(output_shaft),home_rotation@tool_axis,(-120,120),30,2,0.5)

    def grip_point(y,z):
        return home(grip_rotation@np.array([grip_profile['reference_x_mm'],y,z])*0.001+grip_offset)

    def grip_pivot(role):
        return grip_point(*grip_profile['pivots_yz_mm'][role])

    grip_axis = home_rotation@grip_rotation@np.array([1,0,0])
    joint('gripper','gripper_mount','lever_lower',grip_pivot('lever_lower'),grip_axis,(-40,0),3,0.12,0.06)
    joint('gripper_upper','gripper_mount','lever_upper',grip_pivot('lever_upper'),grip_axis,(0,40),3,0.12,0.06)
    joint('gripper_pinion','gripper_mount','pinion',grip_pivot('pinion'),grip_axis,(0,60),0.5,0.03,0.02)
    joint('follower_lower_joint','gripper_mount','follower_lower',grip_pivot('follower_lower'),grip_axis,
          (-90,90),passive=True)
    joint('follower_upper_joint','gripper_mount','follower_upper',grip_pivot('follower_upper'),grip_axis,
          (-90,90),passive=True)
    joint('finger_lower_joint','lever_lower','finger_lower',grip_pivot('finger_lower'),grip_axis,
          (-100,100),passive=True)
    joint('finger_upper_joint','lever_upper','finger_upper',grip_pivot('finger_upper'),grip_axis,
          (-100,100),passive=True)
    joint('lower_loop','follower_lower','finger_lower',grip_pivot('return_lower'),grip_axis,
          (-100,100),passive=True,loop=True)
    joint('upper_loop','follower_upper','finger_upper',grip_pivot('return_upper'),grip_axis,
          (-100,100),passive=True,loop=True)
    rig={'reviewed':True,'assembly':'exports/assembly.json','up_axis':'Z','base':'base','links':links,
         'joints':joints,'loop_joints':loops,
         'couplings':{'gripper_upper':{'source':'gripper','ratio':-1},
                      'gripper_pinion':{'source':'gripper','ratio':grip_profile['pinion_ratio']}},
         'passive_joints':[j['name'] for j in joints if j['passive']],
         'tool_center_m':grip_point(*grip_profile['tool_center_mm'][1:]).tolist(),
         'tool_axis_world':(home_rotation@tool_axis).tolist(),
         'tool_link':'gripper_mount',
         'gripper_source':grip_profile['source'],
         'gripper_control':{'open_rad':grip_profile['open_rad'],'closed_rad':grip_profile['closed_rad']},
         'default_recording':'recordings/pick_place_gripper_new.json',
         'grasp_height_m':0.016,
         'physics_dt':1/240,
         'workpiece_position_m':[0.01,-0.18,0.011], 'workpiece_size_m':0.02,
         'assumptions':['Joint axes and mounting translations measured from STEP cylindrical surfaces.',
                        'Simulation limits and drive gains are conservative engineering settings, not Fusion constraints.',
                        'Plastic density 1240 kg/m3; motor/link masses estimated for simulation.',
                        'Shoulder rest pose lifted 35 degrees from the supplied folded CAD pose.',
                        'Rotating gear and bearing centered on socket bore (CAD eccentricity below 1.1 mm).',
                        '4 mm base mounting clearance and 4 mm wrist horn offset; mechanical adapters need fabrication review.',
                        'Gripper gears use synchronized position drives; finger four-bar loops are physical constraints.']}
    if 'stepper' in cad:
        rig['base_drive']={'mode':'ideal_direct_1_to_1','cad':'NEMA 17 Motor.step',
            'housing_link':'base','shaft_link':'shoulder_mount','joint':'base_yaw',
            'transmission_geometry':False,'hardware_mounting_verified':False}
        rig['assumptions'].extend([
            'NEMA housing is fixed below the base; output shaft rotates with base_yaw.',
            'No belt, pulley or gearbox: ideal 1:1 coaxial coupling for simulation only.',
            'Centered motor mounting and shaft-to-platform coupler are provisional; original offset belt-drive mount is not reused.',
            'Motor housing mass estimated at 0.28 kg, shaft at 0.003 kg; base drive torque remains a simulation setting.'])
    (OUT/'assembly.json').write_text(json.dumps({'version':1,'units':'m','bodies':bodies},indent=2))
    (ROOT/'rig.json').write_text(json.dumps(rig,indent=2))
    report={k:v for k,v in rig.items() if k in ['assumptions','couplings','passive_joints','base_drive','gripper_source','gripper_control']}
    report.update(body_count=len(bodies),link_count=len(links),joint_count=len(joints),loop_count=len(loops))
    (ROOT/'assembly_report.json').write_text(json.dumps(report,indent=2))
    print('Assembled',len(bodies),'CAD components into',len(links),'rigid links;',len(loops),'four-bar loop closures.')


if __name__=='__main__':
    main()
