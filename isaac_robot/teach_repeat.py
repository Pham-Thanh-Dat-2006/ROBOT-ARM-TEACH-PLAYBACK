"""Isaac Sim 6.1: joint sliders, physics-step recording and physical-contact replay."""
import argparse
import hashlib
import json
from pathlib import Path
from model import Trajectory
from mqtt_sync import IsaacMqttBridge, MQTT_ROOM


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--scene', type=Path, default=Path(__file__).with_name('robot_scene.usda'))
    parser.add_argument('--recording', type=Path, default=None)
    parser.add_argument('--headless', action='store_true')
    parser.add_argument('--smoke-steps', type=int, default=0)
    parser.add_argument('--rig', type=Path, default=Path(__file__).with_name('rig.json'))
    parser.add_argument('--demo-test', action='store_true')
    parser.add_argument('--replay-test', action='store_true')
    parser.add_argument('--mqtt-room', type=str, default=MQTT_ROOM)
    parser.add_argument('--mqtt-mode', choices=['off', 'real_to_sim', 'sim_to_real'], default='off')
    args = parser.parse_args()
    if not args.scene.is_file():
        parser.error('Missing robot_scene.usda. Export Fusion and complete rig.json first; see README.md.')
    digest = hashlib.sha256(args.scene.read_bytes()).hexdigest()
    rig = json.loads(args.rig.read_text())
    if args.recording is None:
        args.recording=Path(__file__).resolve().parent/rig.get('default_recording','recordings/pick_place.json')
    from isaacsim import SimulationApp
    app = SimulationApp({'headless': args.headless,'renderer':'RaytracedLighting'})
    subscription = None
    mqtt_bridge = IsaacMqttBridge(room=args.mqtt_room)
    try:
        import numpy as np
        import omni.usd
        import omni.timeline
        import omni.physx
        import omni.ui as ui
        import omni.kit.app
        manager = omni.kit.app.get_app().get_extension_manager()
        manager.set_extension_enabled_immediate('isaacsim.core.experimental.prims', True)
        from isaacsim.core.experimental.prims import Articulation, RigidPrim
        from isaacsim.core.simulation_manager import SimulationManager
        print('Loading robot stage...', flush=True)
        omni.usd.get_context().open_stage(str(args.scene.resolve()))
        while omni.usd.get_context().get_stage_loading_status()[2] > 0:
            app.update()
        # Dat canh tay len hop de dieu khien (trang/den, 3 nut vang + 3 LED) giong robot that
        # chi trong che do hien thi/Digital Twin (giu nguyen san cho --demo-test / --replay-test).
        if not args.demo_test and not args.replay_test:
            from pxr import UsdGeom, UsdPhysics, Gf
            st = omni.usd.get_context().get_stage()
            box_h = 0.080
            # Ha mat ban xuong z = -0.080 m de hop de (cao 8 cm) dung tren mat ban, chan robot o z = 0
            fl = st.GetPrimAtPath('/World/Floor')
            if fl.IsValid():
                op = fl.GetAttribute('xformOp:translate')
                if op.IsValid():
                    op.Set(Gf.Vec3d(0.0, 0.0, -box_h - 0.025))
                UsdGeom.Gprim(fl).CreateDisplayColorAttr([Gf.Vec3f(0.42, 0.34, 0.26)])
            wp = st.GetPrimAtPath('/World/Workpiece')
            if wp.IsValid():
                op = wp.GetAttribute('xformOp:translate')
                if op.IsValid():
                    cur = op.Get()
                    op.Set(Gf.Vec3d(float(cur[0]), float(cur[1]), -box_h + 0.012))
            UsdGeom.Xform.Define(st, '/World/BaseBox')
            def _make_part(path, pos, scale, rgb, collide=False):
                c = UsdGeom.Cube.Define(st, path)
                c.CreateSizeAttr(1.0)
                c.AddTranslateOp().Set(Gf.Vec3d(*pos))
                c.AddScaleOp().Set(Gf.Vec3f(*scale))
                c.CreateDisplayColorAttr([Gf.Vec3f(*rgb)])
                if collide:
                    UsdPhysics.CollisionAPI.Apply(c.GetPrim())
            # Than hop trang (22 x 19 x 7.5 cm) + mat tren den (flush z = 0 ngay duoi chan robot)
            _make_part('/World/BaseBox/Body', (0.0, 0.0, -0.0425), (0.22, 0.19, 0.075), (0.92, 0.93, 0.95), True)
            _make_part('/World/BaseBox/TopPlate', (0.0, 0.0, -0.0025), (0.224, 0.194, 0.005), (0.10, 0.11, 0.13), True)
            # Cong tac nguon den + 3 nut vang (TEACH/SAVE/REPEAT) + 3 den LED (Do/Vang/Xanh) mat truoc (-Y)
            _make_part('/World/BaseBox/PowerSwitch', (-0.065, -0.098, -0.046), (0.018, 0.008, 0.024), (0.08, 0.08, 0.09))
            for idx_b, (bx, led_rgb) in enumerate([
                (0.005, (0.90, 0.18, 0.18)),
                (0.036, (0.96, 0.72, 0.10)),
                (0.067, (0.15, 0.82, 0.30)),
            ]):
                _make_part(f'/World/BaseBox/Btn{idx_b}', (bx, -0.099, -0.052), (0.016, 0.010, 0.016), (0.96, 0.80, 0.10))
                _make_part(f'/World/BaseBox/Led{idx_b}', (bx, -0.098, -0.032), (0.009, 0.008, 0.009), led_rgb)
        if not args.headless:
            from omni.kit.viewport.utility import get_active_viewport
            viewport=get_active_viewport()
            if viewport:
                viewport.camera_path='/World/Camera'
        timeline = omni.timeline.get_timeline_interface()
        SimulationManager.set_physics_dt(rig.get('physics_dt',1/120))
        robot = Articulation('/World/Robot')
        workpiece = RigidPrim('/World/Workpiece')
        timeline.play()
        for _ in range(30):
            app.update()
        names = robot.dof_names
        if not names:
            raise RuntimeError('No movable joints found.')
        low, high = [x.numpy()[0].astype(float) for x in robot.get_dof_limits()]
        if not np.all(np.isfinite(low)) or not np.all(np.isfinite(high)):
            raise RuntimeError('All controlled joints need finite limits.')
        from pxr import UsdPhysics
        stage = omni.usd.get_context().get_stage()
        angular = [bool(stage.GetPrimAtPath('/World/Robot/' + name).IsA(UsdPhysics.RevoluteJoint))
                   for name in names]
        rate = np.array([0.5 if value else 0.02 for value in angular])
        passive = set(rig.get('passive_joints', []))
        couplings = rig.get('couplings', {})
        controlled = [i for i, name in enumerate(names) if name not in passive]
        independent = [i for i in controlled if names[i] not in couplings]
        target = robot.get_dof_positions().numpy()[0].astype(float)
        state = {'mode': 'manual', 'time': 0.0, 'track': Trajectory(names),
                 'measured':Trajectory(names),'object': None, 'loop': False, 'steps': 0,
                 'message': 'Ready','demo':None,'demo_segment':-1,'demo_result':None,
                 'max_object_z':0.0,'callback_error':None, 'mqtt_mode': 'off'}
        status = None

        def set_mqtt_mode(new_mode):
            if new_mode == 'off':
                mqtt_bridge.stop()
                state['mqtt_mode'] = 'off'
                show('MQTT Sync: OFF')
                return
            if not mqtt_bridge.start():
                state['mqtt_mode'] = 'off'
                show('MQTT loi: ' + (mqtt_bridge.error or 'Khong ket noi duoc'))
                return
            state['mqtt_mode'] = new_mode
            show('MQTT Sync: ' + new_mode + ' (room=' + args.mqtt_room + ')')

        if args.mqtt_mode != 'off':
            set_mqtt_mode(args.mqtt_mode)

        def show(message):
            state['message'] = message
            if status:
                status.text = message
            print(message,flush=True)

        def capture_object():
            positions, rotations = workpiece.get_world_poses()
            return {'positions': positions.numpy().tolist(), 'orientations': rotations.numpy().tolist()}

        def reset_object():
            obj = state['object']
            workpiece.set_world_poses(positions=obj['positions'], orientations=obj['orientations'])
            workpiece.set_velocities(linear_velocities=[[0,0,0]],angular_velocities=[[0,0,0]])
            state['max_object_z']=float(obj['positions'][0][2])

        def record():
            state.update(mode='record', time=0.0, track=Trajectory(names), measured=Trajectory(names),
                         object=capture_object())
            initial=robot.get_dof_positions().numpy()[0].astype(float)
            initial[controlled]=np.clip(initial,low,high)[controlled]
            state['track'].append(0.0, initial)
            state['measured'].append(0.0, robot.get_dof_positions().numpy()[0])
            show('Recording joint commands and measured feedback. Teach the complete pick/place sequence.')

        def stop():
            nonlocal target
            state['mode'] = 'manual'
            state['demo'] = None
            target = robot.get_dof_positions().numpy()[0].astype(float)
            for index, model in models.items():
                model.set_value(float(target[index] * (180/np.pi if angular[index] else 1)))
            show('Stopped; holding current position.')

        def save():
            try:
                track = state['track']
                Trajectory.from_dict(track.to_dict(), names)
                data = track.to_dict()
                data.update(scene_sha256=digest, workpiece=state['object'],
                            recording_kind='position_targets_with_measured_feedback',
                            measured_samples=state['measured'].samples)
                args.recording.parent.mkdir(parents=True, exist_ok=True)
                args.recording.write_text(json.dumps(data, indent=2, allow_nan=False))
                show('Saved: ' + str(args.recording))
            except (ValueError, OSError) as exc:
                show(str(exc))

        def load():
            try:
                data = json.loads(args.recording.read_text())
                if data.get('scene_sha256') != digest:
                    raise ValueError('Recording belongs to a different scene.')
                track = Trajectory.from_dict(data, names)
                if any(np.any(np.array(q)[controlled] < low[controlled]-1e-4) or
                       np.any(np.array(q)[controlled] > high[controlled]+1e-4)
                       for _, q in track.samples):
                    raise ValueError('Recording exceeds joint limits.')
                for _,q in track.samples:
                    for i in controlled:
                        q[i]=float(np.clip(q[i],low[i],high[i]))
                obj = data['workpiece']
                if (np.asarray(obj['positions']).shape != (1, 3) or
                    np.asarray(obj['orientations']).shape != (1, 4) or
                    not np.isfinite(obj['positions']).all() or not np.isfinite(obj['orientations']).all()):
                    raise ValueError('Invalid workpiece pose.')
                state.update(track=track, object=obj)
                show('Loaded: ' + str(args.recording))
            except (ValueError, OSError, KeyError, TypeError) as exc:
                show(str(exc))

        def play():
            if len(state['track'].samples) < 2 or not state['object']:
                show('Record or load a sequence first.')
                return
            state.update(mode='approach', time=0.0)
            show('Returning to taught start pose; workpiece will reset before replay.')

        def demo():
            plan=json.loads(Path(__file__).with_name('demo_plan.json').read_text())
            record()
            initial={name:float(target[i]) for i,name in enumerate(names)}
            state.update(demo=plan,demo_initial=initial,demo_segment=-1,max_object_z=0.0)
            show('Running the CAD-based physical grasp test.')

        def report_demo():
            pos=workpiece.get_world_poses()[0].numpy()[0].astype(float)
            plan=json.loads(Path(__file__).with_name('demo_plan.json').read_text())
            goal=np.array(plan['place_center_m'])
            error=float(np.linalg.norm(pos[:2]-goal[:2]))
            lifted=state['max_object_z']>0.04
            return {'lifted':bool(lifted),'max_object_height_m':float(state['max_object_z']),
                    'final_position_m':pos.tolist(),'placement_xy_error_m':error,
                    'passed':bool(lifted and error<0.04 and pos[2]<0.025)}

        def tick(dt):
            nonlocal target
            state['steps'] += 1
            mode = state['mode']
            state['time'] += dt
            if mode == 'approach':
                initial = np.array(state['track'].samples[0][1])
                target += np.clip(initial-target, -rate*dt, rate*dt)
                actual = robot.get_dof_positions().numpy()[0]
                tolerance = np.array([0.02 if a else 0.001 for a in angular])
                if (np.all(np.abs(actual[controlled]-initial[controlled]) < tolerance[controlled]) and
                    np.all(np.abs(target[controlled]-initial[controlled]) < tolerance[controlled])):
                    reset_object()
                    state.update(mode='replay', time=0.0)
                    show('Replaying')
                elif state['time'] > 30:
                    stop()
                    show('Cannot reach start pose within 30s. Check limits, collisions and drive gains.')
            elif mode == 'replay':
                track = state['track']
                target = np.clip(track.at(state['time']), low, high)
                if state['time'] >= track.samples[-1][0]:
                    if state['loop']:
                        play()
                    else:
                        stop()
                        show('Replay complete. Inspect whether the physical grasp/place succeeded.')
                        if args.replay_test:
                            state['demo_result']=report_demo()
            if mode in ('manual', 'record'):
                desired = target.copy()
                if state['mqtt_mode'] == 'real_to_sim':
                    rx = mqtt_bridge.get_sim_targets()
                    if rx is not None:
                        for i in independent:
                            n = names[i]
                            if n in rx:
                                desired[i] = float(np.clip(rx[n], low[i], high[i]))
                else:
                    for i, model in models.items():
                        desired[i] = model.get_value_as_float() / (180/np.pi if angular[i] else 1)
                if state['demo']:
                    elapsed=state['time']
                    previous=state['demo_initial']
                    for segment, waypoint in enumerate(state['demo']['waypoints']):
                        duration=waypoint['duration']
                        if elapsed<=duration:
                            fraction=max(0,min(1,elapsed/duration))
                            fraction=fraction*fraction*(3-2*fraction)
                            for i in independent:
                                n=names[i]
                                desired[i]=previous[n]+fraction*(waypoint['positions'][n]-previous[n])
                            if segment!=state['demo_segment']:
                                state['demo_segment']=segment
                                show('Grasp test step '+str(segment+1)+'/'+str(len(state['demo']['waypoints'])))
                            break
                        elapsed-=duration
                        previous=waypoint['positions']
                    else:
                        state['demo_result']=report_demo()
                        stop()
                        if args.demo_test:
                            save()
                        show('DEMO RESULT: '+json.dumps(state['demo_result']))
                if state['mqtt_mode'] == 'real_to_sim':
                    target[independent] = desired[independent]
                else:
                    target += np.clip(desired-target, -rate*dt, rate*dt)
            for name, spec in couplings.items():
                target[names.index(name)] = target[names.index(spec['source'])]*spec['ratio']
            robot.set_dof_position_targets([np.clip(target, low, high)[controlled].tolist()],dof_indices=controlled)
            if state['mqtt_mode'] == 'sim_to_real':
                joint_map = {names[i]: float(target[i]) for i in independent}
                mqtt_bridge.publish_from_sim(joint_map)
            obj_z=float(workpiece.get_world_poses()[0].numpy()[0,2])
            state['max_object_z']=max(state['max_object_z'],obj_z)
            if state['mode']=='record':
                actual=robot.get_dof_positions().numpy()[0].astype(float)
                command=actual.copy()
                command[controlled]=np.clip(target,low,high)[controlled]
                state['track'].append(state['time'],command)
                state['measured'].append(state['time'],actual)

        models = {}
        window = ui.Window('Robot arm: Teach / Repeat', width=550, height=650)
        with window.frame:
            with ui.VStack(spacing=8):
                ui.Label('Joint control: degrees for revolute, meters for prismatic')
                grip_settings=rig.get('gripper_control',{'open_rad':-.5,'closed_rad':0})
                ui.Label('Gripper: open %.1f deg; closed %.1f deg' %
                         (np.rad2deg(grip_settings['open_rad']),np.rad2deg(grip_settings['closed_rad'])))
                for i in independent:
                    name = names[i]
                    scale = 180/np.pi if angular[i] else 1
                    with ui.HStack():
                        ui.Label(name, width=160)
                        slider = ui.FloatSlider(min=float(low[i]*scale), max=float(high[i]*scale))
                        slider.model.set_value(float(target[i]*scale))
                        models[i] = slider.model
                with ui.HStack():
                    ui.Button('Record', clicked_fn=record)
                    ui.Button('Stop', clicked_fn=stop)
                with ui.HStack():
                    ui.Button('Save', clicked_fn=save)
                    ui.Button('Load', clicked_fn=load)
                    ui.Button('Replay', clicked_fn=play)
                ui.Button('Run example pick/place', clicked_fn=demo)
                with ui.HStack():
                    ui.Label('Repeat (resets workpiece each cycle)', width=350)
                    repeat = ui.CheckBox()
                    repeat.model.add_value_changed_fn(lambda model: state.update(loop=model.get_value_as_bool()))
                ui.Label('Digital Twin MQTT (ESP32 <-> Isaac Sim, room: ' + args.mqtt_room + ')')
                with ui.HStack():
                    ui.Button('MQTT: OFF', clicked_fn=lambda: set_mqtt_mode('off'))
                    ui.Button('Real -> Sim', clicked_fn=lambda: set_mqtt_mode('real_to_sim'))
                    ui.Button('Sim -> Real', clicked_fn=lambda: set_mqtt_mode('sim_to_real'))
                status = ui.Label('Ready', word_wrap=True)
                ui.Label('Start recording with the gripper open and the workpiece resting on the floor.', word_wrap=True)

        # ---- Cua so Digital Twin Telemetry (hien thong so Real vs Sim thoi gian thuc) ----
        tele_labels = {}
        tele_window = ui.Window('Digital Twin Telemetry', width=480, height=575)
        with tele_window.frame:
            with ui.VStack(spacing=6, style={'margin': 8}):
                ui.Label('DIGITAL TWIN · LIVE TELEMETRY', style={'font_size': 16, 'color': 0xFF7EE787})
                tele_labels['conn'] = ui.Label('MQTT: OFF | Broker: broker.emqx.io', style={'color': 0xFFFFA198})
                tele_labels['rate'] = ui.Label('RX: 0.0 Hz | Age: -- ms | Pkts RX: 0 / TX: 0', style={'color': 0xFFA5D6FF})
                ui.Separator(height=6)
                ui.Label('REAL ROBOT STATUS', style={'font_size': 13, 'color': 0xFF79C0FF})
                tele_labels['robot_mode'] = ui.Label('Robot Mode: WAITING FOR ESP32...', style={'font_size': 14, 'color': 0xFF9AA5B1})
                ui.Separator(height=6)
                ui.Label('JOINT TRACKING (REAL vs ISAAC SIM)', style={'font_size': 13, 'color': 0xFF79C0FF})
                with ui.HStack(height=20):
                    ui.Label('Joint', width=92, style={'color': 0xFF9AA5B1})
                    ui.Label('Real', width=86, style={'color': 0xFF9AA5B1})
                    ui.Label('Sim', width=86, style={'color': 0xFF9AA5B1})
                    ui.Label('Err', width=68, style={'color': 0xFF9AA5B1})
                    ui.Label('Vel', width=80, style={'color': 0xFF9AA5B1})
                for jname in ['base_yaw', 'shoulder', 'elbow', 'wrist_pitch', 'wrist_roll', 'gripper']:
                    with ui.HStack(height=22):
                        ui.Label(jname, width=92)
                        tele_labels[jname + '_real'] = ui.Label('--', width=86, style={'color': 0xFF7EE787})
                        tele_labels[jname + '_sim'] = ui.Label('--', width=86, style={'color': 0xFFA5D6FF})
                        tele_labels[jname + '_err'] = ui.Label('--', width=68, style={'color': 0xFFFFD580})
                        tele_labels[jname + '_vel'] = ui.Label('--', width=80, style={'color': 0xFFCCCCCC})
                ui.Separator(height=6)
                ui.Label('GRIPPER & WORKPIECE', style={'font_size': 13, 'color': 0xFF79C0FF})
                tele_labels['grip_state'] = ui.Label('Gripper: --')
                tele_labels['obj_xyz'] = ui.Label('Workpiece XYZ (mm): --')
                tele_labels['raw_esp'] = ui.Label('ESP32 Raw: --', word_wrap=True, style={'color': 0xFF9AA5B1})
                ui.Separator(height=6)
                ui.Label('SIMULATION ENGINE', style={'font_size': 13, 'color': 0xFF79C0FF})
                tele_labels['sim_info'] = ui.Label('Physics: 120 Hz | Steps: 0')

        import time as _time
        tele_state = {'last_ui': 0.0, 'prev_q': None, 'prev_t': _time.monotonic()}

        def update_telemetry():
            now_t = _time.monotonic()
            if now_t - tele_state['last_ui'] < 0.08:  # ~12 Hz UI refresh cho muot
                return
            dt_ui = max(1e-3, now_t - tele_state['prev_t'])
            tele_state['last_ui'] = now_t
            tele_state['prev_t'] = now_t

            st = mqtt_bridge.get_stats()
            if state['mqtt_mode'] == 'off':
                tele_labels['conn'].text = f"MQTT: STANDBY | Room: {st['room']}"
                tele_labels['conn'].style = {'color': 0xFF9AA5B1}
            elif st['connected']:
                tele_labels['conn'].text = f"MQTT: ONLINE ● [{state['mqtt_mode'].upper()}] | {st['room']}"
                tele_labels['conn'].style = {'color': 0xFF7EE787}
            else:
                tele_labels['conn'].text = f"MQTT: CONNECTING... | {st['host']}"
                tele_labels['conn'].style = {'color': 0xFFFFA198}

            age_str = f"{st['age_ms']:.0f} ms" if st['age_ms'] >= 0 else '-- ms'
            tele_labels['rate'].text = f"RX: {st['rx_hz']:.1f} Hz | Age: {age_str} | RX: {st['rx_count']} / TX: {st['tx_count']}"

            if state['mqtt_mode'] == 'sim_to_real':
                tele_labels['robot_mode'].text = 'Robot Mode: SIM -> REAL (Controlled by Isaac Sim)'
                tele_labels['robot_mode'].style = {'font_size': 14, 'color': 0xFF79C0FF}
            else:
                rmode = st.get('robot_mode', 'OFFLINE')
                mode_ui = {
                    'TEACH':              ('TEACH (Free-hand Teaching)',          0xFFFFD580),
                    'RECORDING':          ('RECORDING ● (Continuous Motion)',     0xFFFF7B72),
                    'REPEAT_PTS':         ('REPEAT ▶ (Playing Waypoints)',        0xFF7EE787),
                    'REPEAT_LOOP':        ('REPEAT LOOP ↻ (Waypoints)',           0xFF7EE787),
                    'REPEAT_SPLINE':      ('REPEAT ▶ (Playing Smooth Spline)',    0xFF7EE787),
                    'REPEAT_SPLINE_LOOP': ('REPEAT LOOP ↻ (Smooth Spline)',       0xFF7EE787),
                    'HOLD':               ('HOLD (Position Locked)',              0xFFA5D6FF),
                    'WEB_LIVE':           ('WEB CONTROL · LIVE (192.168.4.1)',    0xFFD2A8FF),
                    'WEB_REPEAT':         ('WEB CONTROL · REPEAT (192.168.4.1)',  0xFFD2A8FF),
                    'WEB_READY':          ('WEB CONTROL · READY (192.168.4.1)',   0xFFD2A8FF),
                    'WEB_IDLE':           ('WEB CONTROL · IDLE (Motors Off)',     0xFF9AA5B1),
                    'WEB_STOP':           ('WEB CONTROL · E-STOP',                0xFFFF7B72),
                    'UNKNOWN':            ('ONLINE (Old FW - no mode tag)',       0xFFA5D6FF),
                    'OFFLINE':            ('OFFLINE / WAITING FOR ESP32...',      0xFFFFA198),
                }
                label_txt, label_col = mode_ui.get(rmode, (rmode, 0xFFCCCCCC))
                tele_labels['robot_mode'].text = f'Robot Mode: {label_txt}'
                tele_labels['robot_mode'].style = {'font_size': 14, 'color': label_col}

            q_now = robot.get_dof_positions().numpy()[0].astype(float)
            q_prev = tele_state['prev_q'] if tele_state['prev_q'] is not None else q_now
            vel_rad = (q_now - q_prev) / dt_ui
            tele_state['prev_q'] = q_now.copy()

            sim_rx = st['sim_targets']
            if state['mqtt_mode'] == 'real_to_sim' and sim_rx is not None:
                for i in independent:
                    n = names[i]
                    if n in sim_rx and i in models:
                        val = float(np.clip(sim_rx[n], low[i], high[i]))
                        models[i].set_value(val * (180/np.pi if angular[i] else 1))
            for jname in ['base_yaw', 'shoulder', 'elbow', 'wrist_pitch', 'wrist_roll', 'gripper']:
                if jname not in names:
                    continue
                idx = names.index(jname)
                sim_deg = float(np.rad2deg(q_now[idx]))
                vel_dps = float(np.rad2deg(vel_rad[idx]))
                tele_labels[jname + '_sim'].text = f"{sim_deg:+6.1f}°"
                tele_labels[jname + '_vel'].text = f"{vel_dps:+5.0f}°/s"
                if sim_rx is not None and jname in sim_rx:
                    real_deg = float(np.rad2deg(sim_rx[jname]))
                    err_deg = abs(real_deg - sim_deg)
                    tele_labels[jname + '_real'].text = f"{real_deg:+6.1f}°"
                    tele_labels[jname + '_err'].text = f"{err_deg:4.1f}°"
                else:
                    tele_labels[jname + '_real'].text = '--'
                    tele_labels[jname + '_err'].text = '--'

            if 'gripper' in names:
                g_deg = float(np.rad2deg(q_now[names.index('gripper')]))
                open_pct = max(0.0, min(100.0, (-g_deg / 37.2) * 100.0))
                g_tag = 'CLOSED (GRASP)' if open_pct < 15.0 else ('OPEN' if open_pct > 75.0 else 'PARTIAL')
                tele_labels['grip_state'].text = f"Gripper: {g_tag} | Open: {open_pct:.0f}% ({g_deg:.1f}°)"

            wpos = workpiece.get_world_poses()[0].numpy()[0].astype(float) * 1000.0
            tele_labels['obj_xyz'].text = f"Workpiece (mm): X={wpos[0]:+.1f}  Y={wpos[1]:+.1f}  Z={wpos[2]:+.1f}  (Max Z={state['max_object_z']*1000:.1f})"
            if st['raw'] is not None:
                b, s0, s1, s2, s3, s4 = st['raw']
                tele_labels['raw_esp'].text = f"ESP32: Base={b:.0f} step | Servos={s0:.0f}°/{s1:.0f}°/{s2:.0f}°/{s3:.0f}°/{s4:.0f}°"
            else:
                tele_labels['raw_esp'].text = 'ESP32: Waiting for telemetry packets...'

            pdt_ms = rig.get('physics_dt', 1/120) * 1000.0
            tele_labels['sim_info'].text = f"Physics: {1000.0/pdt_ms:.0f} Hz ({pdt_ms:.2f} ms) | Steps: {state['steps']} | Mode: {state['mode'].upper()}"
        def checked_tick(dt):
            if state['callback_error']:
                return
            try:
                tick(dt)
            except Exception:
                import traceback
                state['callback_error']=traceback.format_exc()
        subscription = omni.physx.get_physx_interface().subscribe_physics_step_events(checked_tick)
        if args.demo_test:
            demo()
        elif args.replay_test:
            load()
            if len(state['track'].samples)<2:
                raise RuntimeError('Replay test could not load the recording.')
            play()
        while app.is_running():
            app.update()
            if not args.headless:
                update_telemetry()
            if state['callback_error']:
                raise RuntimeError(state['callback_error'])
            if (args.demo_test or args.replay_test) and state['demo_result'] is not None:
                result_name='replay_test_result.json' if args.replay_test else 'demo_test_result.json'
                state['demo_result']['scene_sha256']=digest
                Path(__file__).with_name(result_name).write_text(json.dumps(state['demo_result'],indent=2))
                if not state['demo_result']['passed']:
                    raise RuntimeError('Physical grasp test failed; see demo_test_result.json')
                print('REPLAY TEST PASSED' if args.replay_test else 'DEMO TEST PASSED',flush=True)
                break
            if args.smoke_steps and state['steps'] >= args.smoke_steps:
                q=robot.get_dof_positions().numpy()[0]
                if not np.isfinite(q).all():
                    raise RuntimeError('Non-finite joint state.')
                print('SMOKE OK:', names, 'steps:', state['steps'],'q:',q.tolist(),flush=True)
                break
    except Exception:
        import traceback
        traceback.print_exc()
        import sys
        sys.stderr.flush()
        raise
    finally:
        subscription = None
        mqtt_bridge.stop()
        import sys
        app.close(exit_code=1 if sys.exc_info()[0] else 0)


if __name__ == '__main__':
    main()
