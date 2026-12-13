"""
Cau noi dong bo thoi gian thuc: Robot Arm (ESP32) <-> NVIDIA Isaac Sim (may Remote) qua MQTT.
Cai thu vien tren may remote:
    pip install paho-mqtt
(Hoac ben trong moi truong Python cua Isaac Sim: ./python.sh -m pip install paho-mqtt)

1) Test ket noi nhanh (chua can mo Isaac Sim):
    python isaac_mqtt_sync.py --test

2) Dung trong Isaac Sim (Script Editor / Standalone Python):
    from isaac_mqtt_sync import RobotArmMqttBridge
    bridge = RobotArmMqttBridge(room="duy_robotarm_01", mode="real_to_sim")
    bridge.start()
    # Trong vong lap physics step cua Isaac Sim:
    #   - Neu mode == "real_to_sim":
    #       pos_rad = bridge.get_isaac_joint_positions()
    #       if pos_rad is not None:
    #           robot.set_joint_positions(pos_rad)
    #   - Neu mode == "sim_to_real":
    #       bridge.send_from_isaac(robot.get_joint_positions())
"""

import argparse
import math
import threading
import time
import paho.mqtt.client as mqtt

# ============================================================
# CAU HINH KHOP GIUA ROBOT THAT VA FILE USD/URDF TRONG ISAAC SIM
# Thu tu 6 truc: [De(stepper), Vai, Khuyu, Co tay gap, Co tay xoay, Kep]
# ============================================================
MQTT_HOST = "broker.emqx.io"
MQTT_PORT = 1883
MQTT_ROOM = "duy_robotarm_01"

# So xung STEP cua de cho 1 radian (200 buoc x 16 microstep = 3200 xung / 2*pi rad)
BASE_PULSES_PER_RAD = 3200.0 / (2.0 * math.pi)

# Chieu quay (+1 hoac -1) va goc 0 tuong ung giua servo (0..180 deg) voi khop URDF (rad).
# Vi du: neu trong Isaac Sim goc 0 rad ung voi servo 90 deg -> dat OFFSET = 90.0.
SERVO_ZERO_DEG = [60.0, 120.0, 120.0, 90.0, 90.0]
JOINT_SIGN = [1.0, 1.0, 1.0, 1.0, 1.0, 1.0]


class RobotArmMqttBridge:
    def __init__(self, room=MQTT_ROOM, host=MQTT_HOST, port=MQTT_PORT, mode="real_to_sim"):
        self.room = room
        self.host = host
        self.port = port
        self.mode = mode  # "real_to_sim" hoac "sim_to_real"
        self.topic_state = f"robotarm/{room}/state"
        self.topic_cmd = f"robotarm/{room}/cmd"

        self._lock = threading.Lock()
        self._latest_rad = None
        self._latest_raw = None
        self._last_send = 0.0

        self.client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2)
        self.client.on_connect = self._on_connect
        self.client.on_message = self._on_message

    def _on_connect(self, client, userdata, flags, reason_code, properties=None):
        print(f"[MQTT] Da ket noi {self.host}:{self.port} (code={reason_code})")
        client.subscribe(self.topic_state)

    def _on_message(self, client, userdata, msg):
        if msg.topic != self.topic_state:
            return
        try:
            parts = msg.payload.decode("utf-8").strip().split(",")
            if len(parts) != 6:
                return
            base_pulses = float(parts[0])
            servos_deg = [float(x) for x in parts[1:]]

            rad = [JOINT_SIGN[0] * (base_pulses / BASE_PULSES_PER_RAD)]
            for i in range(5):
                deg_rel = servos_deg[i] - SERVO_ZERO_DEG[i]
                rad.append(JOINT_SIGN[i + 1] * math.radians(deg_rel))

            with self._lock:
                self._latest_raw = (base_pulses, servos_deg)
                self._latest_rad = rad
        except Exception:
            pass

    def start(self):
        self.client.connect(self.host, self.port, keepalive=30)
        self.client.loop_start()

    def stop(self):
        self.client.loop_stop()
        self.client.disconnect()

    def get_isaac_joint_positions(self):
        """Tra ve list 6 goc (radian) moi nhat tu robot that de gan vao Isaac Sim."""
        with self._lock:
            return list(self._latest_rad) if self._latest_rad is not None else None

    def get_latest_raw(self):
        with self._lock:
            return self._latest_raw

    def send_from_isaac(self, joint_positions_rad, max_hz=20.0):
        """Gui 6 goc (radian) tu Isaac Sim sang ESP32 (gioi han 20 Hz de muot)."""
        now = time.monotonic()
        if now - self._last_send < 1.0 / max_hz:
            return
        self._last_send = now

        base_pulses = int(round(JOINT_SIGN[0] * float(joint_positions_rad[0]) * BASE_PULSES_PER_RAD))
        servos_deg = []
        for i in range(5):
            deg = SERVO_ZERO_DEG[i] + JOINT_SIGN[i + 1] * math.degrees(float(joint_positions_rad[i + 1]))
            deg = max(0.0, min(180.0, deg))
            servos_deg.append(deg)

        payload = f"{base_pulses},{servos_deg[0]:.1f},{servos_deg[1]:.1f},{servos_deg[2]:.1f},{servos_deg[3]:.1f},{servos_deg[4]:.1f}"
        self.client.publish(self.topic_cmd, payload)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="Test MQTT Bridge giua ESP32 va Isaac Sim")
    parser.add_argument("--room", default=MQTT_ROOM, help="Ten phong MQTT (khop Config.h)")
    parser.add_argument("--test", action="store_true", help="In goc nhan duoc tu ESP32")
    args = parser.parse_args()

    bridge = RobotArmMqttBridge(room=args.room)
    bridge.start()
    print(f"Dang lang nghe {bridge.topic_state} ... (Ctrl+C de thoat)")
    try:
        while True:
            raw = bridge.get_latest_raw()
            if raw is not None:
                print(f"Real -> Sim | Base={raw[0]:.0f} | Servos(deg)={raw[1]}")
            time.sleep(0.2)
    except KeyboardInterrupt:
        bridge.stop()
