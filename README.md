# Robot Arm — Teach & Playback qua web

Firmware chính: **`robot_arm_web/robot_arm_web.ino`**. ESP32 phát Wi-Fi, điện thoại mở web để điều khiển 1 step và 5 servo, ghi tư thế và chạy lại chuỗi. Web nằm sẵn trong firmware, không cần internet, hosting hoặc nạp filesystem.

## Phần cứng đang giả định

- ESP32 DevKit / WROOM-32, NEMA17 + **A4988**.
- **PCA9685 tại địa chỉ 0x40** điều khiển 5 servo. Cần xác nhận đây đúng là mạch mở rộng của bạn.
- Tạm gán MG996R cho vai/khuỷu và MG90S cho hai trục cổ tay/kẹp. Đổi theo cơ khí thực tế.
- Dạy bằng lệnh trên web; chưa hỗ trợ cầm tay robot để ghi góc thực.

## Đấu dây tín hiệu

| ESP32 | Thiết bị |
| --- | --- |
| GPIO22 | A4988 STEP |
| GPIO23 | A4988 DIR |
| GPIO27 | A4988 ENABLE, LOW để bật |
| GPIO21 | PCA9685 SDA |
| GPIO19 | PCA9685 SCL |
| Không nối GPIO | PCA9685 OE (cấu hình hiện tại không dùng OE) |
| 3V3 | PCA9685 VCC và A4988 VDD (logic) |
| GND | GND chung của các mạch và nguồn |

**Cấu hình hiện tại:** `PCA_OE_PIN = -1`, OE không nối ESP32. STEP dùng GPIO22, DIR dùng GPIO23; GPIO18 không được firmware web sử dụng.

| Kênh PCA9685 | Khớp tạm gán | Góc lệnh mặc định |
| --- | --- | --- |
| 0 | Vai | 0–180° |
| 1 | Khuỷu | 0–180° |
| 2 | Cổ tay gập | 0–180° |
| 3 | Cổ tay xoay | 0–180° |
| 4 | Kẹp | 0–180° |

**OE cần ở mức LOW để xuất PWM.** Board Adafruit có kéo xuống sẵn nên OE là chân tùy chọn; module khác cần kiểm tra điện trở kéo xuống, nếu không có thì nối OE về GND. Xem [mô tả chân OE](https://learn.adafruit.com/16-channel-pwm-servo-driver/pinouts).

Không dùng OE, firmware tắt xung 5 kênh qua I²C khi nhả động cơ và tắt các kênh sau khi khởi tạo PCA9685. Nếu ESP32 reset trong khi PCA9685 vẫn có nguồn, xung cũ có thể tiếp tục cho tới khi khởi tạo xong; nếu mất I²C thì không bảo đảm lệnh nhả servo thực hiện được. Có thể bổ sung OE vào một GPIO trống sau này bằng cách đổi `PCA_OE_PIN`.

Đấu nguồn động cơ A4988, RESET/SLEEP, tụ nguồn, microstep và giới hạn dòng theo hướng dẫn của module trước khi chạy. Vị trí đế tính bằng **xung STEP**, không phải độ; mặc định chỉ cho phép −200…200 xung từ mốc 0. Đổi microstep/tỉ số truyền sẽ thay đổi góc quay tương ứng.

## Nguồn servo

Servo dùng nguồn ngoài theo đúng thông số linh kiện, không lấy dòng động cơ từ ESP32. **VCC logic của PCA9685 khác với V+ cấp servo**. V+ trên nhiều board PCA9685 là một đường nguồn chung cho tất cả kênh.

Nếu dùng 6 V cho MG996R và 5 V cho MG90S: cấp dây dương của từng nhóm servo từ buck tương ứng, lấy tín hiệu từ PCA9685, nối GND chung. **Không nối chung hai đầu ra buck 5 V và 6 V vào đường V+**. Kiểm tra board thực tế và khả năng cấp dòng của buck khi các servo cùng chịu tải.

## Nạp chương trình

1. Arduino IDE → Boards Manager → cài **esp32 by Espressif Systems**, chọn board ESP32 phù hợp, ví dụ ESP32 Dev Module cho WROOM-32.
2. Library Manager → cài **Adafruit PWM Servo Driver Library**, chấp nhận cài **Adafruit BusIO** khi được đề nghị. Firmware web không dùng ESP32Servo.
3. Mở `robot_arm_web/robot_arm_web.ino`; giữ `Config.h`, `Motion.h`, `Program.h`, `WebUI.h` cùng thư mục.
4. Kiểm tra/chỉnh `Config.h` rồi Upload. Serial Monitor: **115200 baud** để xem địa chỉ IP.
5. Kết nối điện thoại với Wi-Fi **RobotArm-Teach**, mật khẩu **robotarm123**.
6. Chọn giữ kết nối dù Wi-Fi không có internet, mở **http://192.168.4.1**. Nếu IP khác, dùng IP in trên Serial Monitor.

Có thể đổi tên Wi-Fi và mật khẩu (ít nhất 8 ký tự) trong `Config.h`. Giữ web mở trên một thiết bị điều khiển khi chạy.

## Dạy và chạy lại

1. Khi chưa bật động cơ, đặt đế tại **mốc 0 đã đánh dấu trên cơ khí**, đỡ các khớp. Đánh dấu xác nhận rồi bấm **Bật điều khiển**. Đế được đặt tọa độ 0; 5 servo nhận góc khởi tạo mặc định 90°. Servo có thể di chuyển ngay tại bước này.
2. Tích chọn các khớp muốn điều khiển cùng lúc, chỉnh mục tiêu rồi bấm **Chạy nhóm** ở thanh cố định cuối màn hình. Dùng **Chọn cả 6**, **Chỉ 5 servo** hoặc **Bỏ chọn** để chọn nhanh. Khớp không chọn giữ nguyên vị trí. Nút **Chạy riêng khớp này** chỉ chạy một khớp, không phụ thuộc ô chọn nhóm.
3. Thời gian di chuyển và chờ trên web tính bằng **giây** (ví dụ `2` và `0.5`). Kéo thanh trượt/nhập số/nút ± chỉ sửa mục tiêu, chưa gửi chuyển động. Nút ± đổi servo 5 độ lệnh hoặc đế 10 xung mỗi lần. Đợi robot chạy xong rồi bấm **Ghi tư thế hiện tại** để ghi toàn bộ 6 trục. Lặp lại để có các điểm gắp → nâng → thả; kẹp là servo thứ 5.
4. Bấm **Lưu bộ nhớ** để ghi danh sách RAM vào NVS. Tối đa **60 điểm**. Chỉ thao tác lưu mới ghi flash.
5. Bấm **Chạy chuỗi**. Chọn **Lặp lại** nếu muốn robot quay về điểm đầu sau điểm cuối và chạy tiếp. Robot đi từ vị trí hiện tại đến điểm đầu trước.
6. **DỪNG** hủy chuyển động và playback, giữ lệnh vị trí/lực động cơ. **Mở khóa sau dừng** cho phép nhận lệnh mới; không tiếp tục đoạn đang dang dở. Chạy chuỗi lại sẽ bắt đầu từ điểm đầu.
7. **Nhả động cơ** tắt ENABLE của step và tắt xung servo qua I²C, có thể làm tay robot mất lực giữ. Sau đó cần đặt lại mốc đế và bật điều khiển lại. Nếu I²C lỗi, web báo chưa xác nhận tắt xung servo.

**Về vị trí bắt đầu:** khi đã bật điều khiển và robot đang đứng yên, bấm nút này để chạy êm từ vị trí lệnh hiện tại về đế 0 và `START_DEG` (mặc định 90° cho cả 5 servo). Nút này không đặt lại bộ đếm step tại chỗ và không tự tìm home. Khi đang khóa sau dừng, phải mở khóa trước. Thời gian về tối thiểu 4 giây, có thể dài hơn theo giới hạn tốc độ/gia tốc.

Các thanh trượt và ô nhập là **mục tiêu**, tự đồng bộ khi bật điều khiển, về vị trí bắt đầu, playback hoặc dừng. Số bên cạnh tên khớp là **vị trí lệnh hiện tại**. Khi robot đứng yên, cập nhật trạng thái không ghi đè giá trị bạn đang nhập dở.

**Chạy nhóm** gửi một yêu cầu chung, dùng cùng đường nội suy cho các trục đã chọn. Các trục cùng bắt đầu/kết thúc lệnh; đây không phải xác nhận chúng đến đích vật lý cùng lúc vì không có cảm biến phản hồi. Firmware kiểm tra toàn bộ mục tiêu trước khi chạy: chỉ một giá trị sai/thiếu cũng từ chối cả nhóm. Nút **DỪNG** hủy chuyển động của cả nhóm và giữ lệnh vị trí. **Lấy vị trí hiện tại** bỏ các giá trị mục tiêu đang chỉnh, không làm robot chuyển động.

Ví dụ: chọn **Vai** và **Khuỷu**, đặt 105° và 75°, nhập thời gian 3 giây rồi bấm **Chạy nhóm (2)**. Đế, cổ tay và kẹp giữ nguyên. Sau khi xong, bấm **Ghi tư thế hiện tại** nếu muốn đưa tư thế này vào playback.

Giao diện dùng thẻ khớp, trạng thái có hướng dẫn bước tiếp theo, bố cục một cột trên điện thoại và nút Chạy nhóm/Dừng luôn ở cuối màn hình. Sau khi nạp bản mới, tải lại trang web để nhận giao diện mới. Ảnh tĩnh tham khảo: `preview/robot_arm_web.png`.

Sau khi mất nguồn: chuỗi đã lưu vẫn còn, nhưng robot **không tự chạy và không tự lấy lại tọa độ cơ khí**. Đặt lại mốc đế, bật điều khiển, bấm **Nạp đã lưu**, rồi chạy. Nạp chỉ thay danh sách RAM, không điều khiển động cơ. Xóa danh sách chỉ xóa RAM; bấm Lưu bộ nhớ để ghi đè bản lưu.

## Giới hạn và hiệu chỉnh

- Đây là bản điều khiển vòng hở: góc servo là góc lệnh; tọa độ step là số xung đã phát. Mất bước, trượt cơ khí hoặc di chuyển bằng tay có thể làm sai vị trí. Chưa có công tắc home/limit, encoder hoặc phản hồi lực.
- Mốc 0 phải cùng một vị trí vật lý trong mỗi phiên để chuỗi đã lưu có ý nghĩa. Muốn tự tìm mốc khi bật nguồn cần bổ sung cảm biến home.
- Chuyển động dùng đường cong S bậc 5 chung cho 6 trục, vận tốc và gia tốc về 0 ở đầu/cuối đoạn. Đế giới hạn 200 xung/s và 200 xung/s². Servo giới hạn 25 độ lệnh/s, 50 độ lệnh/s² và 180 µs/s tốc độ đổi xung; với dải xung hiện tại, giới hạn hiệu dụng là 18 độ lệnh/s. Nếu thời gian yêu cầu quá ngắn, chương trình tự kéo dài. Hiệu chỉnh theo tải thực tế.
- Xung servo vẫn ở 50 Hz. Các cạnh lên được phân bố trong một chu kỳ thay vì phát đồng thời cả 5 kênh; cách này không bảo đảm loại bỏ giật hoặc thay thế nguồn đủ dòng.
- Vòng lặp web/I2C có thể làm thời gian thực dài hơn thời gian đặt. Không phát dồn xung bù sau khi web chậm. Đây không phải bộ điều khiển thời gian thực cứng.
- Khi trang ngừng gửi trạng thái khoảng 3 giây, firmware khóa chuyển động và giữ tư thế lệnh. Mở lại trang không tự tiếp tục; cần bấm mở khóa. Trình duyệt ở nền/khóa màn hình có thể gây dừng này. Web DỪNG phụ thuộc mạng, không thay nút ngắt nguồn vật lý.
- Cả 5 servo, kể cả kẹp, cho phép **0–180 độ lệnh**, tương ứng **600–2400 µs**. Đây là toàn dải phần mềm, không bảo đảm cơ khí/servo thực quay đủ 180°. Chỉnh riêng `MIN_DEG`, `MAX_DEG`, `START_DEG`, `MIN_US`, `MAX_US` và `REVERSE_SERVO` nếu một khớp chạm cữ. Thử từng khớp không tải từ 90° ra ngoài trước khi chạy nhóm hoặc playback ở hai đầu.
- Dải cũ 1000–2000 µs kết hợp giới hạn 30–150° chỉ cho ra khoảng 1167–1833 µs, nên hành trình có thể nhỏ. Dải mới tăng hành trình dự kiến; thử không tải từng khớp từ 90°, tăng/giảm từng 5–10°. Nếu chạm cữ, kêu gằn hoặc không quay thêm, dừng và thu hẹp giới hạn khớp/dải xung đó. Không ép servo phải đủ 180°.
- Đã tăng `CALIBRATION_VERSION` lên **2** vì đổi ánh xạ xung. Chuỗi lưu bằng bản cũ bị từ chối; cần **dạy lại và lưu lại** để tránh phát lại ở góc cơ khí khác.
- Việc mở giới hạn từ 30–150° (kẹp 40–110°) sang 0–180° không đổi ánh xạ xung, nên chuỗi đã lưu ở phiên bản hiệu chỉnh 2 vẫn nạp được. Web lấy giới hạn từ ESP32: nạp lại firmware rồi tải lại trang để thanh trượt cập nhật.
- Khi đổi hiệu chỉnh, kênh, microstep hoặc tỉ số truyền, **tăng `CALIBRATION_VERSION`** và dạy lại chuỗi. Bộ nạp từ chối dữ liệu sai phiên bản, sai checksum, quá số điểm hoặc ngoài giới hạn.
- Nếu lỗi PCA9685/I2C, firmware dừng và báo lỗi. PCA có thể tiếp tục phát PWM cuối cùng; cần kiểm tra dây và khởi động lại trước khi chạy tiếp.

## Khi servo vẫn giật hoặc yếu

Nguồn người dùng báo là **5,75 V / 15 A**. Đây là thông số danh định, chưa chứng minh điện áp tại servo ổn định khi tải thay đổi. Code không tăng được mô-men cực đại của động cơ.

- Đo ngay dây nguồn tại giắc servo khi nâng tải, kiểm tra sụt áp qua dây/đầu nối và bộ hạ áp. Đảm bảo GND chung giữa ESP32, PCA9685 và nguồn servo.
- So sánh một servo khi tháo tải với lúc đã lắp cơ cấu. Chạy êm không tải nhưng yếu khi nâng thường cần kiểm tra tải, cánh tay đòn, ma sát hoặc tỷ số truyền.
- Sau khi bật điều khiển lần đầu hoặc sau nhả động cơ, không có cảm biến để biết góc thực. Lệnh đầu tiên về 90° vẫn có thể tạo cú giật; nút **Về vị trí bắt đầu** mới dùng nội suy từ vị trí đang được điều khiển. Đỡ tay robot khi bật.
- Hiệu chỉnh riêng từng servo theo [hướng dẫn Adafruit](https://learn.adafruit.com/16-channel-pwm-servo-driver/using-the-adafruit-library). Không tăng điện áp chỉ để bù lực yếu khi chưa xác định nguyên nhân và thông số servo thực tế.

## Các sketch test riêng

- `step_test/step_test.ino`: test STEP/DIR bằng Serial, STEP GPIO22 / DIR GPIO23 / ENABLE GPIO27. Lệnh `m 20`, `m -20`, `x`.
- `servo_test/servo_test.ino`: test **một servo trực tiếp GPIO18**, dùng thư viện ESP32Servo; không đi qua PCA9685. Lệnh `s 90`, `x`.
- Cả hai dùng 115200 baud, Newline. Mỗi lần nạp sketch sẽ thay firmware hiện có.

## Kiểm tra trên máy tính

```powershell
g++ -std=c++11 -Wall -Wextra -Werror tests/motion_test.cpp -o tests/motion_test.exe
.\tests\motion_test.exe
g++ -std=c++11 -Wall -Wextra -Werror -I tests/fakes tests/firmware_test.cpp -o tests/firmware_test.exe
.\tests\firmware_test.exe
node tests/web_ui_test.cjs
```

Test phần planner C++: giới hạn góc/xung, tối đa một xung mỗi tick, tốc độ/gia tốc/tốc độ đổi xung servo, đi đúng điểm cuối, dừng/khởi động lại; kiểm tra dữ liệu lưu, checksum và phiên bản hiệu chỉnh.

Test firmware dùng API phần cứng giả lập trong `tests/fakes`, chạy trực tiếp các handler của sketch: bật/ngắt ngõ ra, từ chối dữ liệu sai, ghi điểm, lưu/nạp, playback/lặp, dừng, từ chối lệnh cũ sau dừng, mất liên lạc, lỗi I2C, xung lệch pha, di chuyển về vị trí bắt đầu và chạy nhóm (kiểm tra đồng thời, giữ khớp không chọn, từ chối cả nhóm khi dữ liệu sai, ghi và dừng nhóm). Không đưa thư mục `tests/fakes` vào thư viện Arduino.

Test JavaScript dùng Node.js với DOM giả lập để kiểm tra reset thanh trượt/ô nhập khi bật, về điểm đầu và dừng, giữ giá trị đang nhập khi đứng yên, chọn khớp chạy nhóm, chuyển giây sang ms và khóa nút khi robot đang chạy/dừng.

Các test C++ và JavaScript trên máy tính đã đạt; đã kiểm tra bố cục trang tĩnh bằng Chrome ở kích thước máy tính và màn hình hẹp. **Bản điều khiển nhóm chưa biên dịch bằng toolchain ESP32 và chưa thử trên robot.** API giả lập và ảnh tĩnh không kiểm chứng được tương thích thư viện, mạng thực, điện, timing thực hay khả năng chịu tải của cơ khí.

Tài liệu API: [Wi-Fi ESP32](https://docs.espressif.com/projects/arduino-esp32/en/latest/api/wifi.html), [Preferences/NVS](https://docs.espressif.com/projects/arduino-esp32/en/latest/api/preferences.html), [Adafruit PCA9685](https://github.com/adafruit/Adafruit-PWM-Servo-Driver-Library).


## Bản nút bấm + biến trở (Teach bằng tay): `robot_arm_buttons/`

Không dùng Wi-Fi/web. Cầm tay các khớp, firmware đọc góc từ **6 biến trở 1 vòng (~270°)** gắn trực tiếp trục từng khớp (tỉ số 1:1). **Chưa biên dịch bằng toolchain ESP32 và chưa thử trên robot** (mới kiểm tra cú pháp bằng g++ với stub).

**Chân (ADC1 only):** biến trở đế=GPIO36, vai=39, khuỷu=34, cổ tay gập=35, cổ tay xoay=32, kẹp=33. Cấp biến trở **3V3/GND**, tụ 0,1 µF ở mỗi chân ADC. Nút nối GPIO→nút→GND: TEACH=13, LƯU=14, PLAY=25, DỪNG=26. LED GPIO2. Các chân STEP/DIR/ENABLE/I²C giữ như bản web. Đổi trong `Config.h`.

**Quy trình**
1. Bật công tắc nguồn. Robot ở trạng thái nhả lực (LED nháy nhanh = chưa đặt tư thế bắt đầu).
2. **Tự tay đặt robot vào tư thế bắt đầu** (mọi servo ≈ `START_DEG`, mặc định 90°; đế = mốc 0) rồi bấm **TEACH** → firmware lấy giá trị biến trở lúc đó làm gốc (LED sáng liên tục). Giữ TEACH >1,5 s để đặt lại gốc.
3. Dùng tay đưa các khớp tới vị trí, bấm **LƯU** để ghi một điểm (tối đa 60). Giữ **LƯU** >1,5 s để ghi vào bộ nhớ. Điểm đã lưu tự nạp khi bật nguồn.
4. **PLAY**: chạy chuỗi một lần. Giữ PLAY >1,5 s: chạy lặp. Robot đi từ vị trí tay đang đặt tới điểm đầu trong 3 s rồi chạy tiếp.
5. **DỪNG**: dừng nhưng giữ lực. Bấm DỪNG hoặc TEACH lần nữa để nhả lực về TEACH. PLAY khi đang dừng sẽ chạy lại từ điểm đầu. Giữ DỪNG >1,5 s ở TEACH: xóa danh sách RAM.

Serial 115200 in giá trị ADC thô (chưa đặt gốc) hoặc tư thế hiện tại để kiểm tra chiều biến trở: nếu góc đọc ngược chiều servo, đặt `POT_REVERSE` của khớp đó là `true`.

**Lưu ý an toàn**
- Khi nhả lực servo, khớp chịu tải sẽ **rơi theo trọng lực**; đỡ tay robot. Khi PLAY, servo nhận đúng góc đọc từ biến trở nên không giật, miễn biến trở khớp với cơ khí.
- Firmware từ chối ghi/chạy nếu biến trở ngắt dây (ADC sát 0/4095) hoặc góc vượt giới hạn.
- Điểm lưu tính theo độ so với tư thế bắt đầu: mỗi lần bật nguồn phải đặt cùng một tư thế bắt đầu vật lý. Đổi biến trở/microstep/tỉ số truyền thì tăng `CALIBRATION_VERSION` và dạy lại.
- Giữ giới hạn đế ±200 xung cho lần thử đầu; `BASE_PULSES_PER_DEG` giả định 200 bước × 16 microstep. Thử không tải trước.
- Biến trở kém chính xác (vài độ). Góc servo đo từ biến trở là góc khớp, còn lệnh servo là góc logic 0–180 → thử và hiệu chỉnh `MIN_US/MAX_US` nếu khớp không đến đúng chỗ.



## Điều khiển trực tiếp trên web (bản `robot_arm_web`)

Trong mục **Chỉnh tư thế** có ô **Điều khiển trực tiếp** (mặc định bật). Sau khi bấm **Bật điều khiển**, kéo thanh trượt hoặc bấm −/＋ thì robot chạy theo ngay, không cần bấm Chạy. Có thể kéo nhiều khớp liên tục.

- Robot bám mục tiêu mượt, có giới hạn tốc độ/gia tốc như mọi chuyển động (`SERVO_MAX_DPS`, `BASE_MAX_PPS`...), đổi mục tiêu giữa chừng không bị khựng. Ô nhập số có hiệu lực khi bạn nhập xong (Enter hoặc rời ô).
- Muốn đặt mục tiêu trước rồi chạy cùng lúc, tắt ô này và dùng **Chạy nhóm** như cũ.
- **Ghi tư thế**, **Chạy chuỗi**, **Về vị trí bắt đầu** chỉ dùng được khi robot đã đứng yên tại mục tiêu.
- **DỪNG** huỷ ngay chuyển động trực tiếp và giữ tư thế. API: `POST /api/live` với `mask`, `a0..a5`, `epoch`.
- Test C++ (`tests/firmware_test.cpp`) đã đạt; chưa thử trên robot thật, và `tests/web_ui_test.cjs` chưa chạy lại vì máy chưa cài Node.js.
