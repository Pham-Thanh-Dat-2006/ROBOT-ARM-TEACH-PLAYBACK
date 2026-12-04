# Fusion 360 Python Script: Robot Arm Control Box (2-Bay 15A)
# Kich thuoc: 215 x 205 x 70 mm | PCB 10x15cm + Buck 6V 15A + XT60 + KCD4 + 3 nut 12x12x10
# Chay trong Fusion: Shift + S -> Scripts -> chon RobotArmBox -> Run

import adsk.core
import adsk.fusion
import traceback
import math
import os


def run(context):
    ui = None
    try:
        app = adsk.core.Application.get()
        ui = app.userInterface
        design = adsk.fusion.Design.cast(app.activeProduct)
        if not design:
            ui.messageBox('Hay mo mot tai lieu Design moi trong Fusion 360 truoc khi chay script.')
            return

        root = design.rootComponent
        planes = root.constructionPlanes
        sketches = root.sketches
        extrudes = root.features.extrudeFeatures

        # Fusion 360 API dung don vi cm -> quy doi tu mm sang cm
        MM = 0.1

        # ============================================================
        # THONG SO KICH THUOC (mm) - CO THE SUA TRUC TIEP O DAY
        # ============================================================
        box_w = 215.0 * MM       # Rong (X)
        box_d = 205.0 * MM       # Sau (Y)
        box_h = 70.0 * MM        # Cao (Z)
        wall = 3.0 * MM          # Do day thanh vo
        lid_t = 3.0 * MM         # Do day nap mica

        base_lip = 12.0 * MM     # Chan dung mat truoc
        slope_dx = 25.0 * MM     # Do lui mat vat nghieng

        power_bay_w = 82.0 * MM  # Be rong lot long khoang Buck 6V 15A
        part_w = 3.0 * MM        # Do day vach ngan giua
        part_h = 42.0 * MM       # Chieu cao vach ngan

        # PCB 10x15cm dat doc trong khoang phai
        pcb_w = 100.0 * MM
        pcb_d = 150.0 * MM
        pcb_inset = 3.5 * MM
        standoff_h = 10.0 * MM
        pcb_rear_gap = 10.0 * MM

        # Lo linh kien (da cong dung sai in 3D)
        pwr_w = 21.5 * MM        # Cong tac KCD4 15A-20A
        pwr_h = 28.5 * MM
        btn_d = 7.8 * MM         # 3 nut 12x12x10 khong mu (doi 12.5 neu dung mu)
        btn_space = 24.0 * MM
        btn_standoff = 4.5 * MM  # Tru do thanh mach nut phia trong
        led_d = 5.2 * MM

        sensor_d = 12.3 * MM     # GX12-4 cho AS5600 / bien tro truc de
        servo_len = 42.0 * MM    # Khe 5 Servo + 5 day bien tro
        servo_h = 16.0 * MM
        stepper_d = 16.3 * MM    # GX16-4 cho Stepper

        xt60_w = 16.2 * MM       # Giack XT60E-M mat sau
        xt60_h = 8.5 * MM
        xt60_sp = 20.0 * MM
        fuse_d = 12.5 * MM       # De cau chi (doi 15.5 neu dung de cau chi 6x30mm 15A)

        screw_d = 2.9 * MM       # Lo vit M3 bat truc tiep vao nhua (doi 4.2 neu dung oc cay nhiet)

        # ============================================================
        # HAM HO TRO TOA DO & EXTRUDE
        # ============================================================
        def pt_on_sk(sk, x, y, z):
            p = sk.modelToSketchSpace(adsk.core.Point3D.create(x, y, z))
            return adsk.core.Point3D.create(p.x, p.y, 0.0)

        def add_poly_world(sk, pts):
            lines = sk.sketchCurves.sketchLines
            sp = [pt_on_sk(sk, p[0], p[1], p[2]) for p in pts]
            for i in range(len(sp)):
                lines.addByTwoPoints(sp[i], sp[(i + 1) % len(sp)])

        def add_circle_world(sk, x, y, z, diam):
            c = pt_on_sk(sk, x, y, z)
            sk.sketchCurves.sketchCircles.addByCenterRadius(c, diam / 2.0)

        def all_profiles(sk):
            col = adsk.core.ObjectCollection.create()
            for p in sk.profiles:
                col.add(p)
            return col

        def normal_sign(sk, dx, dy, dz):
            n = sk.xDirection.crossProduct(sk.yDirection)
            return 1.0 if n.dotProduct(adsk.core.Vector3D.create(dx, dy, dz)) > 0 else -1.0

        def offset_plane(base_entity, dist_val, dx, dy, dz):
            n = base_entity.geometry.normal
            sign = 1.0 if n.dotProduct(adsk.core.Vector3D.create(dx, dy, dz)) > 0 else -1.0
            inp = planes.createInput()
            inp.setByOffset(base_entity, adsk.core.ValueInput.createByReal(sign * dist_val))
            return planes.add(inp)

        def extrude_profs(profs, dist_val, op, symmetric=False):
            inp = extrudes.createInput(profs, op)
            inp.setDistanceExtent(symmetric, adsk.core.ValueInput.createByReal(dist_val))
            return extrudes.add(inp)

        NEW_BODY = adsk.fusion.FeatureOperations.NewBodyFeatureOperation
        JOIN = adsk.fusion.FeatureOperations.JoinFeatureOperation
        CUT = adsk.fusion.FeatureOperations.CutFeatureOperation

        # ============================================================
        # 1. DUNG KHOI VO HOP CO BAN & TAO RONG THANH DAY 3mm (SHELL)
        # ============================================================
        sk_side = sketches.add(root.yZConstructionPlane)
        add_poly_world(sk_side, [
            (0.0, 0.0, 0.0),
            (0.0, box_d, 0.0),
            (0.0, box_d, box_h),
            (0.0, slope_dx, box_h),
            (0.0, 0.0, base_lip),
        ])
        sgn_x = normal_sign(sk_side, 1, 0, 0)
        ext_shell = extrude_profs(sk_side.profiles.item(0), sgn_x * box_w, NEW_BODY)
        box_body = ext_shell.bodies.item(0)
        box_body.name = 'ControlBox_Body'

        # Tim mat phang dinh (Z = box_h) de Shell rong vao trong 3mm
        top_face = None
        for f in box_body.faces:
            bb = f.boundingBox
            if abs(bb.minPoint.z - box_h) < 0.01 and abs(bb.maxPoint.z - box_h) < 0.01:
                top_face = f
                break

        shell_feats = root.features.shellFeatures
        faces_col = adsk.core.ObjectCollection.create()
        faces_col.add(top_face)
        shell_inp = shell_feats.createInput(faces_col, False)
        shell_inp.insideThickness = adsk.core.ValueInput.createByReal(wall)
        shell_feats.add(shell_inp)

        # ============================================================
        # 2. VACH NGAN 2 KHOANG (CO KHE LUON DAY) & 4 TRU GOC BAT NAP
        # ============================================================
        plane_floor = offset_plane(root.xYConstructionPlane, wall, 0, 0, 1)
        part_x = wall + power_bay_w          # X = 85 mm
        right_bay_x = part_x + part_w        # X = 88 mm

        # Hai doan vach ngan cao 42mm (chua khe day 26mm o Y = 153..179)
        sk_part = sketches.add(plane_floor)
        add_poly_world(sk_part, [
            (part_x, 40.0 * MM, wall),
            (right_bay_x, 40.0 * MM, wall),
            (right_bay_x, 153.0 * MM, wall),
            (part_x, 153.0 * MM, wall),
        ])
        add_poly_world(sk_part, [
            (part_x, 179.0 * MM, wall),
            (right_bay_x, 179.0 * MM, wall),
            (right_bay_x, box_d - wall, wall),
            (part_x, box_d - wall, wall),
        ])
        sgn_z = normal_sign(sk_part, 0, 0, 1)
        extrude_profs(all_profiles(sk_part), sgn_z * part_h, JOIN)

        # Phan chan thap duoi khe luon day (cao 12mm)
        sk_notch = sketches.add(plane_floor)
        add_poly_world(sk_notch, [
            (part_x, 153.0 * MM, wall),
            (right_bay_x, 153.0 * MM, wall),
            (right_bay_x, 179.0 * MM, wall),
            (part_x, 179.0 * MM, wall),
        ])
        extrude_profs(all_profiles(sk_notch), sgn_z * (12.0 * MM), JOIN)

        # 4 tru goc 10x10mm chay thang tu day len dinh (in khong can support)
        boss_sz = 10.0 * MM
        boss_centers = [
            (wall + boss_sz / 2.0, 34.0 * MM),
            (box_w - wall - boss_sz / 2.0, 34.0 * MM),
            (wall + boss_sz / 2.0, box_d - wall - boss_sz / 2.0),
            (box_w - wall - boss_sz / 2.0, box_d - wall - boss_sz / 2.0),
        ]
        sk_boss = sketches.add(plane_floor)
        for bx, by in boss_centers:
            h = boss_sz / 2.0
            add_poly_world(sk_boss, [
                (bx - h, by - h, wall),
                (bx + h, by - h, wall),
                (bx + h, by + h, wall),
                (bx - h, by + h, wall),
            ])
        extrude_profs(all_profiles(sk_boss), sgn_z * (box_h - wall), JOIN)

        # Khoet 4 lo vit M3 tu mat dinh xuong 12mm
        plane_top = offset_plane(root.xYConstructionPlane, box_h, 0, 0, 1)
        sk_boss_holes = sketches.add(plane_top)
        for bx, by in boss_centers:
            add_circle_world(sk_boss_holes, bx, by, box_h, screw_d)
        sgn_down = normal_sign(sk_boss_holes, 0, 0, -1)
        extrude_profs(all_profiles(sk_boss_holes), sgn_down * (12.0 * MM), CUT)

        # ============================================================
        # 3. 4 TRU DO PCB 10x15cm TRONG KHOANG PHAI
        # ============================================================
        pcb_x0 = right_bay_x + 4.0 * MM
        pcb_y0 = (box_d - wall) - pcb_rear_gap - pcb_d
        pcb_holes = [
            (pcb_x0 + pcb_inset, pcb_y0 + pcb_inset),
            (pcb_x0 + pcb_w - pcb_inset, pcb_y0 + pcb_inset),
            (pcb_x0 + pcb_inset, pcb_y0 + pcb_d - pcb_inset),
            (pcb_x0 + pcb_w - pcb_inset, pcb_y0 + pcb_d - pcb_inset),
        ]
        sk_pcb = sketches.add(plane_floor)
        for hx, hy in pcb_holes:
            add_circle_world(sk_pcb, hx, hy, wall, 8.0 * MM)
        extrude_profs(all_profiles(sk_pcb), sgn_z * standoff_h, JOIN)

        plane_pcb_top = offset_plane(root.xYConstructionPlane, wall + standoff_h, 0, 0, 1)
        sk_pcb_holes = sketches.add(plane_pcb_top)
        for hx, hy in pcb_holes:
            add_circle_world(sk_pcb_holes, hx, hy, wall + standoff_h, screw_d)
        extrude_profs(all_profiles(sk_pcb_holes), normal_sign(sk_pcb_holes, 0, 0, -1) * (8.0 * MM), CUT)

        # ============================================================
        # 4. MAT TRUOC VAT NGHIENG: KCD4, 3 NUT 12x12x10, LED & 2 TRU NUT
        # ============================================================
        slope_faces = []
        for f in box_body.faces:
            if isinstance(f.geometry, adsk.core.Plane):
                n = f.geometry.normal
                if abs(n.x) < 0.01 and abs(n.y) > 0.7 and abs(n.z) > 0.2:
                    slope_faces.append(f)
        slope_faces.sort(key=lambda f: f.boundingBox.minPoint.y)
        outer_slope_face = slope_faces[0]
        inner_slope_face = slope_faces[-1]

        # Dung ConstructionPlane trung mat vat de tranh Fusion tu chieu vien mat thanh profile
        plane_outer_slope = offset_plane(outer_slope_face, 0.0, 0, -1, 0)
        plane_inner_slope = offset_plane(inner_slope_face, 0.0, 0, 1, 0)

        slope_dz = box_h - base_lip
        slope_len = math.hypot(slope_dx, slope_dz)
        sin_a = slope_dx / slope_len
        cos_a = slope_dz / slope_len

        def slope_pt(x, s):
            return (x, s * sin_a, base_lip + s * cos_a)

        s_btn = slope_len * 0.45
        btn_xs = [126.0 * MM, 126.0 * MM + btn_space, 126.0 * MM + 2.0 * btn_space]

        sk_front = sketches.add(plane_outer_slope)
        # Lo cong tac KCD4 (tam X = 44mm)
        px, ps = 44.0 * MM, s_btn + 4.0 * MM
        add_poly_world(sk_front, [
            slope_pt(px - pwr_w / 2.0, ps - pwr_h / 2.0),
            slope_pt(px + pwr_w / 2.0, ps - pwr_h / 2.0),
            slope_pt(px + pwr_w / 2.0, ps + pwr_h / 2.0),
            slope_pt(px - pwr_w / 2.0, ps + pwr_h / 2.0),
        ])
        # 3 lo nut TEACH - SAVE - REPEAT
        for bx in btn_xs:
            p = slope_pt(bx, s_btn)
            add_circle_world(sk_front, p[0], p[1], p[2], btn_d)
        # Lo den LED 5mm phia tren nut SAVE
        p_led = slope_pt(btn_xs[1], s_btn + 14.0 * MM)
        add_circle_world(sk_front, p_led[0], p_led[1], p_led[2], led_d)
        extrude_profs(all_profiles(sk_front), 5.0 * MM, CUT, symmetric=True)

        # 2 tru do thanh mach phu 3 nut o mat trong vach nghieng
        mount_xs = [btn_xs[0] - 15.0 * MM, btn_xs[2] + 15.0 * MM]
        sk_bstand = sketches.add(plane_inner_slope)
        for mx in mount_xs:
            p = slope_pt(mx, s_btn)
            add_circle_world(sk_bstand, p[0], p[1], p[2], 7.5 * MM)
        sgn_in = normal_sign(sk_bstand, 0, 1, 0)
        extrude_profs(all_profiles(sk_bstand), sgn_in * btn_standoff, JOIN)

        sk_bhole = sketches.add(plane_inner_slope)
        for mx in mount_xs:
            p = slope_pt(mx, s_btn)
            add_circle_world(sk_bhole, p[0], p[1], p[2], screw_d)
        extrude_profs(all_profiles(sk_bhole), sgn_in * (btn_standoff + 0.2 * MM), CUT)

        # ============================================================
        # 5. MAT HONG PHAI: SENSOR (GX12) - SERVO (KHE) - STEPPER (GX16)
        # ============================================================
        plane_right = offset_plane(root.yZConstructionPlane, box_w, 1, 0, 0)
        sk_right = sketches.add(plane_right)
        z_port = 34.0 * MM

        add_circle_world(sk_right, box_w, 58.0 * MM, z_port, sensor_d)
        add_circle_world(sk_right, box_w, 162.0 * MM, z_port, stepper_d)

        # Khe SERVO bo tron 2 dau (42 x 16 mm, tam Y = 108 mm)
        half_mid = (servo_len - servo_h) / 2.0
        y_srv = 108.0 * MM
        add_circle_world(sk_right, box_w, y_srv - half_mid, z_port, servo_h)
        add_circle_world(sk_right, box_w, y_srv + half_mid, z_port, servo_h)
        add_poly_world(sk_right, [
            (box_w, y_srv - half_mid, z_port - servo_h / 2.0),
            (box_w, y_srv + half_mid, z_port - servo_h / 2.0),
            (box_w, y_srv + half_mid, z_port + servo_h / 2.0),
            (box_w, y_srv - half_mid, z_port + servo_h / 2.0),
        ])
        extrude_profs(all_profiles(sk_right), 5.0 * MM, CUT, symmetric=True)

        # ============================================================
        # 6. MAT HONG TRAI: KHE TAN NHIET CHO BUCK 6V 15A
        # ============================================================
        sk_left = sketches.add(root.yZConstructionPlane)
        for cy in [75.0 * MM, 105.0 * MM, 135.0 * MM]:
            for rz in [20.0 * MM, 27.0 * MM, 34.0 * MM, 41.0 * MM, 48.0 * MM]:
                add_poly_world(sk_left, [
                    (0.0, cy - 11.0 * MM, rz - 1.6 * MM),
                    (0.0, cy + 11.0 * MM, rz - 1.6 * MM),
                    (0.0, cy + 11.0 * MM, rz + 1.6 * MM),
                    (0.0, cy - 11.0 * MM, rz + 1.6 * MM),
                ])
        extrude_profs(all_profiles(sk_left), 5.0 * MM, CUT, symmetric=True)

        # ============================================================
        # 7. MAT SAU: XT60E-M + CAU CHI + KHE TAN NHIET KHOANG MACH
        # ============================================================
        plane_rear = offset_plane(root.xZConstructionPlane, box_d, 0, 1, 0)
        sk_rear = sketches.add(plane_rear)
        z_rear = 36.0 * MM

        # Giack XT60E-M (tam X = 30mm) + 2 lo vit M3
        x_xt = 30.0 * MM
        add_poly_world(sk_rear, [
            (x_xt - xt60_w / 2.0, box_d, z_rear - xt60_h / 2.0),
            (x_xt + xt60_w / 2.0, box_d, z_rear - xt60_h / 2.0),
            (x_xt + xt60_w / 2.0, box_d, z_rear + xt60_h / 2.0),
            (x_xt - xt60_w / 2.0, box_d, z_rear + xt60_h / 2.0),
        ])
        add_circle_world(sk_rear, x_xt - xt60_sp / 2.0, box_d, z_rear, 3.2 * MM)
        add_circle_world(sk_rear, x_xt + xt60_sp / 2.0, box_d, z_rear, 3.2 * MM)

        # Lo de cau chi (tam X = 64mm)
        add_circle_world(sk_rear, 64.0 * MM, box_d, z_rear, fuse_d)

        # Khe tan nhiet mat sau (khoang phai)
        for cx in [118.0 * MM, 148.0 * MM, 178.0 * MM]:
            for rz in [20.0 * MM, 27.0 * MM, 34.0 * MM, 41.0 * MM, 48.0 * MM]:
                add_poly_world(sk_rear, [
                    (cx - 11.0 * MM, box_d, rz - 1.6 * MM),
                    (cx + 11.0 * MM, box_d, rz - 1.6 * MM),
                    (cx + 11.0 * MM, box_d, rz + 1.6 * MM),
                    (cx - 11.0 * MM, box_d, rz + 1.6 * MM),
                ])
        extrude_profs(all_profiles(sk_rear), 5.0 * MM, CUT, symmetric=True)

        # ============================================================
        # 8. NAP MICA TREN (215 x 180 x 3 mm, 4 LO VIT 3.4 mm)
        # ============================================================
        sk_lid = sketches.add(plane_top)
        add_poly_world(sk_lid, [
            (0.0, slope_dx, box_h),
            (box_w, slope_dx, box_h),
            (box_w, box_d, box_h),
            (0.0, box_d, box_h),
        ])
        for bx, by in boss_centers:
            add_circle_world(sk_lid, bx, by, box_h, 3.4 * MM)

        lid_prof = max(sk_lid.profiles, key=lambda p: p.areaProperties().area)
        ext_lid = extrude_profs(lid_prof, normal_sign(sk_lid, 0, 0, 1) * lid_t, NEW_BODY)
        ext_lid.bodies.item(0).name = 'Acrylic_Lid'

        # ============================================================
        # 9. TU DONG XUAT FILE .STEP RA THU MUC CAD VA DESKTOP
        # ============================================================
        export_mgr = design.exportManager
        cad_dir = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
        cad_step = os.path.join(cad_dir, 'RobotArm_ControlBox_215x205x70.step')
        export_mgr.execute(export_mgr.createSTEPExportOptions(cad_step))

        home = os.path.expanduser('~')
        out_dir = os.path.join(home, 'Desktop')
        if not os.path.isdir(out_dir):
            out_dir = os.path.join(home, 'OneDrive', 'Desktop')
        if os.path.isdir(out_dir):
            desktop_step = os.path.join(out_dir, 'RobotArm_ControlBox_215x205x70.step')
            export_mgr.execute(export_mgr.createSTEPExportOptions(desktop_step))
            msg = 'Da dung xong va xuat file STEP tai:\n- ' + cad_step + '\n- ' + desktop_step
        else:
            msg = 'Da dung xong va xuat file STEP tai:\n- ' + cad_step

        ui.messageBox(msg)

    except Exception:
        if ui:
            ui.messageBox('Loi khi chay script:\n{}'.format(traceback.format_exc()))
