# ArmTwin-6D — Cánh Tay Robot 6 Trục Teach & Playback & Digital Twin

> **Cánh tay robot để bàn 5 bậc tự do + tay kẹp (6 trục)** điều khiển bằng **ESP32**, hỗ trợ **cầm tay dạy chuyển động (Teach & Playback)**, **điều khiển trực tiếp qua Web không cần Internet**, và **đồng bộ Bản sao số (Digital Twin) hai chiều thời gian thực với NVIDIA Isaac Sim** qua giao thức MQTT.

---

## 1. Giới thiệu sản phẩm

**ArmTwin-6D** là hệ thống cánh tay robot in 3D chi phí tối ưu, được thiết kế cho học tập, nghiên cứu điều khiển robot, tự động hóa gắp – thả và mô phỏng Digital Twin:

- **6 trục chuyển động hoàn chỉnh:**
  - **Trục đế xoay (Base Yaw):** Động cơ bước NEMA17 + driver A4988 (tỉ số truyền 4.5:1) gắn cảm biến góc từ trường **AS5600 (12-bit, I²C)** đọc vị trí đa vòng chính xác.
  - **5 khớp Servo (Vai, Khuỷu, Cổ tay gập, Cổ tay xoay, Tay kẹp):** Điều khiển qua mạch mở rộng **PCA9685 (16 kênh PWM)** kết hợp **dây phản hồi biến trở trong servo** nối về ADC của ESP32 để đọc góc thực khi cầm tay di chuyển.
- **3 chế độ hoạt động tích hợp trong 1 firmware duy nhất (`robot_arm_all`):**
  1. **Teach & Playback bằng 3 nút bấm vật lý (`TEACH`, `SAVE`, `REPEAT`):** Cầm trực tiếp tay robot để dạy **từng điểm (Waypoint)** hoặc **ghi quỹ đạo liên tục (Continuous Motion)**; tự động trích xuất điểm đặc trưng (Ramer–Douglas–Peucker) + nội suy **Catmull–Rom Spline** giúp phát lại êm mượt, hỗ trợ **Auto-Grip** tự kẹp chặt vật và lưu vĩnh viễn vào bộ nhớ Flash (NVS).
  2. **Điều khiển qua Web trên điện thoại/máy tính:** Chỉ cần kết nối Wi-Fi do ESP32 phát (`RobotArm-Teach`) và mở `http://192.168.4.1`, hệ thống **tự động chuyển sang chế độ Web** (kéo thanh trượt phản hồi trực tiếp, chạy nhóm đồng bộ, ghi/phát chuỗi). Ngắt Wi-Fi sẽ tự trả về chế độ nút bấm.
  3. **Digital Twin hai chiều trên NVIDIA Isaac Sim 6.1:** Đồng bộ góc thực tế **Real → Sim** (40 Hz qua MQTT) kèm bảng **Telemetry HUD** thời gian thực, hoặc điều khiển ngược **Sim → Real** từ thanh trượt trong Isaac Sim.

---

## 2. Hình ảnh sản phẩm

### Thiết kế cơ khí (CAD) & Nguyên mẫu thực tế

| Thiết kế CAD lắp ráp (Cánh tay + Hộp điều khiển) | Nguyên mẫu in 3D thực tế |
| :---: | :---: |
| ![Mô hình CAD ArmTwin-6D](docs/images/cad_assembly.jpg) | ![Cánh tay robot thực tế](docs/images/real_hardware.jpg) |

### Giao diện Web điều khiển & Mô phỏng Digital Twin (NVIDIA Isaac Sim)

| Giao diện Web điều khiển (`192.168.4.1`) | Mô phỏng Digital Twin trên NVIDIA Isaac Sim |
| :---: | :---: |
| ![Giao diện Web điều khiển](preview/robot_arm_web.png) | ![Mô phỏng NVIDIA Isaac Sim](docs/images/isaac_sim.jpg) |

---

## 3. Cấu trúc mã nguồn

```text
robotarm/
├── robot_arm_all/          # [KHUYÊN DÙNG] Firmware gộp 3-trong-1 (Nút bấm + Web + Isaac Sim MQTT)
├── robot_arm_buttons/      # Firmware riêng cho chế độ 3 nút bấm (không Wi-Fi)
├── robot_arm_web/          # Firmware riêng cho chế độ Web (Wi-Fi AP)
├── robot_arm_isaac/        # Firmware riêng cho 3 nút bấm + Isaac Sim MQTT
├── isaac_robot/            # Bộ mô phỏng NVIDIA Isaac Sim 6.1 (USD scene, teach_repeat.py, mqtt_sync.py)
├── cad/                    # File thiết kế CAD hộp điều khiển & nắp hộp in 3D (.stl, script Fusion 360)
├── preview/                # Bản xem trước giao diện Web chạy trực tiếp trên trình duyệt (mock API)
├── step_test/              # Sketch test nhanh động cơ bước qua Serial
├── servo_test/             # Sketch test nhanh 1 servo qua Serial
├── tests/                  # Bộ unit test C++ kiểm tra nội suy quỹ đạo và logic firmware
└── platformio.ini          # Cấu hình build/upload bằng PlatformIO (all, buttons, web, isaac)
```

---

## 4. Phần cứng & Sơ đồ đấu dây

### Linh kiện chính
- Vi điều khiển **ESP32 DevKit / WROOM-32**
- 1× Động cơ bước **NEMA17** + Driver **A4988** (Full-step: `MS1/MS2/MS3` để trống, tỉ số truyền đế **4.5:1**)
- 1× Cảm biến góc từ trường **AS5600** (gắn trục động cơ bước, địa chỉ I²C `0x36`)
- 1× Mạch mở rộng servo **PCA9685** (địa chỉ I²C `0x40`) + 5× Servo (MG996R cho Vai/Khuỷu, MG90S/MG996R cho Cổ tay/Kẹp, có câu dây chân giữa biến trở ra ngoài)
- 3× Nút nhấn (`TEACH`, `SAVE`, `REPEAT`) + 3× LED báo trạng thái (nối tiếp điện trở 220–330 Ω)
- Nguồn ngoài riêng cho động cơ bước (12 V) và servo (5–6 V dòng cao, chung GND với ESP32)

### Bảng nối chân ESP32

| Nhóm | Chân ESP32 | Kết nối tới | Ghi chú |
| :--- | :--- | :--- | :--- |
| **Stepper (A4988)** | `GPIO22` / `GPIO23` / `GPIO27` | `STEP` / `DIR` / `ENABLE` | `ENABLE = LOW` để cấp lực |
| **Bus I²C chung** | `GPIO21` (`SDA`) / `GPIO19` (`SCL`) | **PCA9685** (`0x40`) & **AS5600** (`0x36`) | Dùng chung 2 dây I²C, cấp nguồn `3V3` & `GND` |
| **Biến trở 5 servo (ADC1)** | `D34`, `D35`, `D32`, `D33`, `VP (36)` | Vai, Khuỷu, Cổ tay gập, Cổ tay xoay, Kẹp | Điện áp phản hồi 0.6 V – 3.1 V (an toàn cho ADC 3.3 V) |
| **3 nút bấm** | `GPIO13` / `GPIO14` / `GPIO25` | `TEACH` / `SAVE` / `REPEAT` | Nối nút về `GND` (dùng `INPUT_PULLUP`) |
| **LED báo trạng thái** | `GPIO26` / `GPIO18` / `GPIO4` | LED `TEACH` / `SAVE` / `REPEAT` | Nối qua điện trở 220–330 Ω về `GND` |
| **LED mạng (Onboard)** | `GPIO2` | LED xanh có sẵn trên ESP32 | Nháy chậm: tìm Wi-Fi · Nháy nhanh: tìm MQTT · Sáng đứng: đã kết nối |

**Thứ tự kênh trên PCA9685:** `CH0`: Vai · `CH1`: Khuỷu · `CH2`: Cổ tay gập · `CH3`: Cổ tay xoay · `CH4`: Kẹp.

---

## 5. Hướng dẫn tải code & cài đặt

### Bước 1: Tải mã nguồn về máy
```bash
git clone https://github.com/nguyendinhkhanhduy/robotarm.git
cd robotarm
```
*(Hoặc nhấn nút **Code → Download ZIP** trên GitHub rồi giải nén.)*

### Bước 2: Cài đặt môi trường & nạp Firmware cho ESP32

#### Cách A: Dùng Arduino IDE (Khuyên dùng)
1. Mở **Arduino IDE** → **Boards Manager** → cài gói **`esp32` by Espressif Systems** → chọn board **ESP32 Dev Module**.
2. Vào **Library Manager** → cài 2 thư viện:
   - **`Adafruit PWM Servo Driver Library`** (chọn cài kèm `Adafruit BusIO`)
   - **`PubSubClient`** (by Nick O'Leary)
3. Mở file **`robot_arm_all/robot_arm_all.ino`** (giữ nguyên các file `Config.h`, `Motion.h`, `Program.h`, `WebUI.h` nằm cùng thư mục).
4. Mở tab **`Config.h`** và sửa thông tin Wi-Fi nhà/4G để đồng bộ Isaac Sim (nếu dùng):
   ```cpp
   constexpr char WIFI_SSID[] = "TEN_WIFI_CUA_BAN";
   constexpr char WIFI_PASS[] = "MAT_KHAU_WIFI"; // Để "" nếu Wi-Fi không có mật khẩu
   constexpr char MQTT_ROOM[] = "duy_robotarm_01"; // Đặt trùng với isaac_robot/mqtt_sync.py
   ```
5. Nhấn **Upload** để nạp vào ESP32. Mở **Serial Monitor (115200 baud)** để xem trạng thái khởi động và IP.

#### Cách B: Dùng PlatformIO
```bash
pio run -e all -t upload
pio device monitor -b 115200
```
*(Có thể thay `-e all` bằng `-e buttons`, `-e web`, hoặc `-e isaac` nếu muốn nạp bản riêng lẻ.)*

### Bước 3: Cài đặt phần mô phỏng NVIDIA Isaac Sim (Tùy chọn)
Trên máy Linux đã cài **NVIDIA Isaac Sim 6.1**:
1. Cài thư viện `paho-mqtt` vào môi trường Python của Isaac Sim:
   ```bash
   /home/<user>/isaacsim/isaac-sim-standalone-6.1.0-linux-x86_64/python.sh -m pip install paho-mqtt
   ```
2. Kiểm tra tên phòng `DEFAULT_ROOM` trong `isaac_robot/mqtt_sync.py` khớp với `MQTT_ROOM` trong `Config.h`.
3. Chạy mô phỏng (nhớ thoát môi trường conda nếu đang bật):
   ```bash
   conda deactivate
   cd isaac_robot
   bash run_isaac.sh
   ```

---

## 6. Hướng dẫn sử dụng

### Chế độ 1: Dạy & Phát lại bằng 3 nút bấm (Mặc định khi không bắt Wi-Fi ESP32)
1. **Vào chế độ dạy (`TEACH`):** Nhấn nút `TEACH` để nhả lực động cơ (LED `TEACH` sáng) — lúc này bạn có thể cầm tay robot di chuyển tự do.
2. **Ghi chuyển động (`SAVE`):**
   - **Ghi từng điểm (Waypoint):** Đưa tay tới vị trí mong muốn → nhấn nhả `SAVE` (tối đa 60 điểm). Giữ `SAVE` lúc đang đứng yên hoặc hoàn tất sẽ tự lưu vào bộ nhớ Flash (NVS).
   - **Ghi quỹ đạo liên tục (Continuous):** Giữ nút `SAVE` và di chuyển tay robot liên tục theo đường mong muốn → thả nút để hệ thống tự lọc mượt bằng **Catmull–Rom Spline** và lưu vào NVS.
3. **Phát lại (`REPEAT`):**
   - Nhấn `REPEAT` để chạy 1 chu kỳ (hoặc giữ để lặp lại liên tục).
   - Nhấn `TEACH` hoặc `REPEAT` lần nữa để dừng an toàn.
4. **Lệnh hiệu chỉnh nhanh qua Serial Monitor (115200 baud):**
   - `zero`: Đặt lại mốc 0 cho cảm biến góc đế AS5600.
   - `cal` / `clearcal`: Hiệu chỉnh lại dải điện áp biến trở servo hoặc về mặc định.

### Chế độ 2: Điều khiển trực tiếp qua Web trên điện thoại / máy tính
1. Trên điện thoại, bắt Wi-Fi **`RobotArm-Teach`** (mật khẩu: **`robotarm123`**). Chọn *Giữ kết nối Wi-Fi dù không có Internet*.
2. Mở trình duyệt và truy cập **`http://192.168.4.1`** → ESP32 tự động chuyển sang chế độ Web.
3. Nhấn **Bật điều khiển**, sau đó:
   - Kéo thanh trượt các khớp để **điều khiển trực tiếp** theo thời gian thực (hoặc tắt *Điều khiển trực tiếp* để chọn nhiều khớp rồi bấm **Chạy nhóm**).
   - Bấm **Ghi tư thế hiện tại** → **Lưu bộ nhớ** → **Chạy chuỗi** để phát lại.
   - Bấm **DỪNG** bất kỳ lúc nào để dừng khẩn cấp, hoặc **Nhả động cơ** khi xong việc.
4. Khi ngắt kết nối Wi-Fi `RobotArm-Teach` trên điện thoại (~2 giây), robot tự trả quyền điều khiển về lại 3 nút bấm.

### Chế độ 3: Đồng bộ Digital Twin với NVIDIA Isaac Sim
1. Đảm bảo LED xanh onboard (`GPIO2`) trên ESP32 **sáng đứng** (đã kết nối Wi-Fi & MQTT Broker `broker.emqx.io`).
2. Trên cửa sổ điều khiển của Isaac Sim:
   - Bấm **`Real -> Sim`**: Cánh tay ảo trong Isaac Sim di chuyển đồng thời theo cánh tay thật (khi cầm tay dạy, khi bấm `REPEAT`, hoặc khi kéo trên Web). Cửa sổ **Digital Twin Telemetry** hiển thị góc từng khớp, trạng thái kết nối và tốc độ gói tin.
   - Bấm **`Sim -> Real`**: Kéo thanh trượt trong Isaac Sim để điều khiển cánh tay thật ngoài đời.
   - Bấm **`MQTT: OFF`**: Ngắt đồng bộ.

---

## 7. Kiểm thử trên máy tính & Lưu ý an toàn

### Chạy Unit Test C++ cho bộ nội suy quỹ đạo
```powershell
g++ -std=c++11 -Wall -Wextra -Werror tests/motion_test.cpp -o tests/motion_test.exe
.\tests\motion_test.exe
g++ -std=c++11 -Wall -Wextra -Werror -I tests/fakes tests/firmware_test.cpp -o tests/firmware_test.exe
.\tests\firmware_test.exe
```

### Lưu ý an toàn khi vận hành
- **Không lấy nguồn động cơ từ chân 5V/3V3 của ESP32:** Luôn cấp nguồn ngoài riêng cho servo và A4988, nối chung dây `GND`.
- **Đỡ tay robot khi nhả lực:** Khi bấm `TEACH` hoặc `Nhả động cơ`, các khớp chịu tải nặng sẽ hạ xuống theo trọng lực.
- **Thử không tải trước khi chạy nhanh:** Nếu đổi cơ khí, microstep hoặc tỉ số truyền, cần cập nhật lại trong `Config.h` và dạy lại quỹ đạo.
