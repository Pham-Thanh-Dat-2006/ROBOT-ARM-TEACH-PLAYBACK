"""MQTT Digital Twin bridge cho isaac_robot/teach_repeat.py (ESP32 <-> Isaac Sim 6.1).

Cai thu vien trong Python cua Isaac Sim (chay 1 lan tren may remote):
    /home/dhqg/isaacsim/isaac-sim-standalone-6.1.0-linux-x86_64/python.sh -m pip install paho-mqtt
"""
import math
import socket
import threading
import time

# ============================================================
# ANH XA KHOP GIUA ROBOT THAT (ESP32) VA ISAAC SIM (demo_plan.json)
# ============================================================
MQTT_HOST = 'broker.emqx.io'
MQTT_PORT = 1883
MQTT_ROOM = 'duy_robotarm_01'

# Truc de: 4.5 vong step x 200 xung/vong (Full step) = 900 xung / 1 vong de (2*pi rad)
BASE_PULSES_PER_RAD = (4.5 * 200.0) / (2.0 * math.pi)

# Goc servo (do) tuong ung voi 0 rad trong Isaac Sim (da hieu chinh theo tu the chu L thuc te)
ZERO_DEG = {
    'shoulder': 64.2,
    'elbow': 67.6,
    'wrist_pitch': 180.0,
    'wrist_roll': 136.8,
}

# Chieu quay (+1.0 hoac -1.0). Neu khop nao trong Isaac Sim quay nguoc robot that thi doi dau o day.
SIGN = {
    'base_yaw': -1.0,
    'shoulder': 1.0,
    'elbow': -1.0,
    'wrist_pitch': 1.0,
    'wrist_roll': 1.0,
}

# He so ti le Real -> Sim (giam wrist_pitch xuong 0.50 de khong bi phong dai goc).
REAL_TO_SIM_SCALE = {
    'base_yaw': 1.0,
    'shoulder': 1.0,
    'elbow': 1.0,
    'wrist_pitch': 0.79,
    'wrist_roll': 1.0,
}

# Bu goc tinh trong Isaac Sim (don vi: do). Da hieu chinh theo tu the chu L thuc te.
SIM_OFFSET_DEG = {
    'base_yaw': 0.0,
    'shoulder': 0.0,
    'elbow': 0.0,
    'wrist_pitch': 52.6,
    'wrist_roll': 0.0,
}

# Kep: Isaac Sim 0.0 rad = dong, -0.65 rad = mo | Robot that: 155 deg = dong, 0 deg = mo
GRIPPER_SIM_OPEN_RAD = -0.65
GRIPPER_SIM_CLOSED_RAD = 0.0
GRIPPER_REAL_OPEN_DEG = 0.0
GRIPPER_REAL_CLOSED_DEG = 155.0


class IsaacMqttBridge:
    def __init__(self, room=MQTT_ROOM, host=MQTT_HOST, port=MQTT_PORT):
        self.room = room
        self.host = host
        self.port = port
        self.topic_state = f'robotarm/{room}/state'
        self.topic_cmd = f'robotarm/{room}/cmd'
        self.connected = False
        self.error = None
        self._lock = threading.Lock()
        self._latest_sim = None  # dict: joint_name -> rad
        self._latest_raw = None  # tuple: (base_pulses, s0, s1, s2, s3, s4)
        self._robot_mode = 'UNKNOWN'  # TEACH, RECORDING, REPEAT_*, HOLD, WEB_*
        self._last_rx = 0.0
        self._last_tx = 0.0
        self._rx_count = 0
        self._tx_count = 0
        self._rx_hz = 0.0
        self._client = None

    def start(self):
        if self._client is not None:
            return True
        try:
            import paho.mqtt.client as mqtt
        except ImportError:
            self.error = 'Chua cai paho-mqtt (chay: python.sh -m pip install paho-mqtt)'
            return False

        try:
            if hasattr(mqtt, 'CallbackAPIVersion'):
                client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2)
            else:
                client = mqtt.Client()
            client.on_connect = self._on_connect
            client.on_disconnect = self._on_disconnect
            client.on_message = self._on_message
            client.reconnect_delay_set(min_delay=1, max_delay=5)
            client.connect_async(self.host, self.port, keepalive=15)
            client.loop_start()
            self._client = client
            self.error = None
            return True
        except Exception as exc:
            self.error = str(exc)
            return False

    def stop(self):
        if self._client is not None:
            try:
                self._client.loop_stop()
                self._client.disconnect()
            except Exception:
                pass
            self._client = None
        self.connected = False

    def _on_connect(self, client, userdata, flags, reason_code, properties=None):
        self.connected = True
        try:
            sock = client.socket()
            if sock is not None:
                sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        except Exception:
            pass
        client.subscribe(self.topic_state)

    def _on_disconnect(self, *args, **kwargs):
        self.connected = False

    def _on_message(self, client, userdata, msg):
        if msg.topic != self.topic_state:
            return
        try:
            parts = msg.payload.decode('utf-8').strip().split(',')
            if len(parts) < 6:
                return
            base_pulses = float(parts[0])
            s0, s1, s2, s3, s4 = [float(x) for x in parts[1:6]]
            robot_mode = parts[6].strip().upper() if len(parts) >= 7 and parts[6].strip() else 'UNKNOWN'

            t_grip = (s4 - GRIPPER_REAL_OPEN_DEG) / (GRIPPER_REAL_CLOSED_DEG - GRIPPER_REAL_OPEN_DEG)
            t_grip = max(0.0, min(1.0, t_grip))
            grip_rad = GRIPPER_SIM_OPEN_RAD + t_grip * (GRIPPER_SIM_CLOSED_RAD - GRIPPER_SIM_OPEN_RAD)

            sim_map = {
                'base_yaw': SIGN['base_yaw'] * REAL_TO_SIM_SCALE['base_yaw'] * (base_pulses / BASE_PULSES_PER_RAD) + math.radians(SIM_OFFSET_DEG['base_yaw']),
                'shoulder': SIGN['shoulder'] * REAL_TO_SIM_SCALE['shoulder'] * math.radians(s0 - ZERO_DEG['shoulder']) + math.radians(SIM_OFFSET_DEG['shoulder']),
                'elbow': SIGN['elbow'] * REAL_TO_SIM_SCALE['elbow'] * math.radians(s1 - ZERO_DEG['elbow']) + math.radians(SIM_OFFSET_DEG['elbow']),
                'wrist_pitch': SIGN['wrist_pitch'] * REAL_TO_SIM_SCALE['wrist_pitch'] * math.radians(s2 - ZERO_DEG['wrist_pitch']) + math.radians(SIM_OFFSET_DEG['wrist_pitch']),
                'wrist_roll': SIGN['wrist_roll'] * REAL_TO_SIM_SCALE['wrist_roll'] * math.radians(s3 - ZERO_DEG['wrist_roll']) + math.radians(SIM_OFFSET_DEG['wrist_roll']),
                'gripper': grip_rad,
            }
            now_m = time.monotonic()
            with self._lock:
                if self._last_rx > 0.0:
                    dt = now_m - self._last_rx
                    if dt > 1e-4:
                        inst_hz = 1.0 / dt
                        self._rx_hz = inst_hz if self._rx_hz == 0.0 else (0.8 * self._rx_hz + 0.2 * inst_hz)
                self._latest_sim = sim_map
                self._latest_raw = (base_pulses, s0, s1, s2, s3, s4)
                self._robot_mode = robot_mode
                self._last_rx = now_m
                self._rx_count += 1
        except Exception:
            pass

    def get_sim_targets(self):
        """Tra ve dict {ten_khop: radian} nhan tu ESP32, hoac None neu chua co."""
        with self._lock:
            return dict(self._latest_sim) if self._latest_sim is not None else None

    def get_stats(self):
        """Tra ve thong so mang & goc tho moi nhat cho bang Digital Twin Telemetry."""
        now_m = time.monotonic()
        with self._lock:
            age_ms = (now_m - self._last_rx) * 1000.0 if self._last_rx > 0.0 else -1.0
            hz = self._rx_hz if (0.0 <= age_ms < 1500.0) else 0.0
            return {
                'connected': self.connected,
                'host': self.host,
                'room': self.room,
                'rx_count': self._rx_count,
                'tx_count': self._tx_count,
                'rx_hz': hz,
                'age_ms': age_ms,
                'raw': self._latest_raw,
                'robot_mode': self._robot_mode if (0.0 <= age_ms < 1500.0) else 'OFFLINE',
                'sim_targets': dict(self._latest_sim) if self._latest_sim is not None else None,
            }

    def publish_from_sim(self, joint_map, max_hz=35.0):
        """Gui goc tu Isaac Sim (dict {ten_khop: rad}) sang ESP32 qua MQTT."""
        if self._client is None or not self.connected:
            return
        now = time.monotonic()
        if now - self._last_tx < 1.0 / max_hz:
            return
        self._last_tx = now

        base_rad = float(joint_map.get('base_yaw', 0.0))
        base_pulses = int(round(SIGN['base_yaw'] * base_rad * BASE_PULSES_PER_RAD))

        def to_deg(name):
            sim_deg = math.degrees(float(joint_map.get(name, 0.0))) - SIM_OFFSET_DEG[name]
            deg = ZERO_DEG[name] + SIGN[name] * sim_deg / REAL_TO_SIM_SCALE[name]
            return max(0.0, min(180.0, deg))

        grip_rad = float(joint_map.get('gripper', 0.0))
        t_grip = (grip_rad - GRIPPER_SIM_OPEN_RAD) / (GRIPPER_SIM_CLOSED_RAD - GRIPPER_SIM_OPEN_RAD)
        t_grip = max(0.0, min(1.0, t_grip))
        grip_deg = GRIPPER_REAL_OPEN_DEG + t_grip * (GRIPPER_REAL_CLOSED_DEG - GRIPPER_REAL_OPEN_DEG)

        payload = (
            f"{base_pulses},{to_deg('shoulder'):.1f},{to_deg('elbow'):.1f},"
            f"{to_deg('wrist_pitch'):.1f},{to_deg('wrist_roll'):.1f},{grip_deg:.1f}"
        )
        self._client.publish(self.topic_cmd, payload)
        with self._lock:
            self._tx_count += 1
