# Robot arm đã ghép — Isaac Sim 6.1

Đã ghép bốn file STEP bạn cung cấp, dùng `gripper_new.step` và `NEMA 17 Motor.step`, thành **27 phần CAD, 13 rigid links**, 5 trục tay máy và một điều khiển kẹp. Motor được tách thành thân và trục từ khối CAD gốc. Hai vòng thanh truyền được giữ bằng khớp vật lý; các bánh răng kẹp được đồng bộ bằng lệnh vị trí theo tỉ số truyền.

## Mở robot

Chạy từ terminal:

```bash
cd '/home/dhqg/Robot Arm'
bash isaac_robot/run_isaac.sh
```

Ứng dụng mở cảnh `robot_scene.usda` và bảng **Robot arm: Teach / Repeat**. Các thanh trượt điều khiển đế, vai, khuỷu, gập cổ tay, xoay cổ tay và kẹp. Góc hiển thị theo độ. **Kẹp: 0° là đóng; khoảng −37° là mở.** Các thanh truyền đi theo cơ cấu, không cần điều khiển riêng.

1. Mở kẹp, để vật đứng yên rồi nhấn **Record**.
2. Điều khiển tiếp cận → đóng kẹp → nâng → chuyển vị trí → hạ → mở kẹp → rút tay.
3. Nhấn **Stop → Save**. Bản ghi mặc định: `recordings/pick_place_gripper_new.json`.
4. Nhấn **Replay**. Robot về tư thế đầu, đặt lại vật theo điều kiện ban đầu rồi phát lại. **Repeat** lặp chu trình và đặt lại vật mỗi vòng. **Stop** dừng và giữ tư thế hiện tại.
5. Sau khi mở ứng dụng lại, nhấn **Load → Replay**.

**Run example pick/place** chạy và ghi chu trình mẫu. Để phát bản ghi đã kiểm chứng:

```bash
bash isaac_robot/run_isaac.sh --recording '/home/dhqg/Robot Arm/isaac_robot/recordings/verification_gripper_new.json'
```

Sau đó nhấn **Load → Replay**. Bản ghi có lệnh vị trí và góc đo được; Replay dùng lệnh đã ghi để giữ lực ép khi vật chặn ngón kẹp. Đây là teach and repeat, chưa có nhận diện vật ở vị trí mới hoặc học AI.

## Kết quả kiểm tra gripper mới

Đã qua 5 kiểm tra tự động, kiểm tra CAD xuất/đọc lại và hai bài thử vật lý (gắp–thả mẫu, phát lại bản ghi). Lượt phát lại nâng vật lên 70.0 mm và đặt lệch đích 0.23 mm trong cảnh mẫu. Xem `validation_report.json`.

## Kết quả

- `robot_scene.usda`: cảnh mô phỏng có khớp, rigid body, drive, vật, ma sát, sàn, camera và ánh sáng.
- `robot_assembled.step`: CAD đã ghép, giữ B-rep và tên nhóm; mở lại được bằng phần mềm đọc STEP. STEP không chứa khớp PhysX/bộ điều khiển.
- `assembly_preview.png`: ảnh kiểm tra vị trí lắp.
- `rig.json`, `assembly_report.json`: cấu hình khớp và các giả định.
- `cad/`, `exports/`: hình học CAD và mesh đã lắp.
- `demo_plan.json`: chu trình mẫu tính bằng động học.
- `recordings/verification_gripper_new.json`: bản ghi bài thử.
- `demo_test_result.json`, `replay_test_result.json`: số đo sau từng bài thử, khi bài thử đã hoàn thành.

## Gripper mới

Đang dùng `gripper_new.step`. Hai ngón được nhận diện qua các lỗ khớp, không theo thứ tự xuất file. Tay đòn chính dài khoảng 20,5 mm thay cho khoảng 40,5 mm; đầu ngón ngắn hơn khoảng 56 mm. Tâm gắp và chu trình mẫu được tính lại. Đóng kẹp ở 0°, mở mẫu ở −37,2°; lực kẹp dùng thông số mô phỏng đã giảm cho cơ cấu nhỏ hơn.

Bản trước được giữ tại `backups/before_gripper_new/`, gồm cảnh USD, CAD, cấu hình và toàn bộ bản ghi. Bản ghi của kẹp cũ không tự chuyển sang kẹp mới vì hình học và điểm gắp đã thay đổi.

## Giới hạn mô hình

**Motor dưới đế hiện dùng dẫn động trực tiếp 1:1 lý tưởng.** Thân NEMA17 cố định dưới đế; trục đồng trục với `base_yaw` và quay cùng bàn quay. Chưa có dây đai, pulley, hộp số hoặc hình học khớp nối. Vị trí gá đồng trục này là phương án mô phỏng tạm, không dùng lại vị trí motor lệch tâm của bộ truyền đai cũ. Cần thiết kế gá/khớp nối và xác minh khả năng chịu tải nếu làm phần cứng.

Trục quay lấy từ mặt trụ CAD; cặp lỗ chân tay và bánh quay cùng cách nhau 27 mm. Bánh quay/vòng bi được đưa về đồng trục đế, sửa độ lệch CAD dưới 1,1 mm. Vai nghỉ cao hơn tư thế CAD 35° để kẹp không xuyên sàn.

Chừa 4 mm ở mặt lắp chân tay và 4 mm ở mặt nối servo cổ tay/gripper. Đây là giả định lắp cho mô phỏng; cần đối chiếu spacer, horn, adapter và bu-lông trước khi chế tạo. **Khối lượng, giới hạn góc và thông số servo là ước tính cho mô phỏng, chưa xác minh cho phần cứng.**

Va chạm giữa các link của robot tắt để răng bánh răng/vít không cản cơ cấu; va chạm với vật và sàn vẫn bật. Chưa có lập kế hoạch tránh chướng ngại khi kéo thanh trượt hoặc về tư thế đầu.

Vật mẫu: khối 20 mm, 20 g, ban đầu tại `(0.01, −0.18, 0.011)` m; vị trí thả mẫu gần `(0.10, −0.15)` m. **Gắp bằng tiếp xúc vật lý**, không gắn vật vào tay bằng joint giả hay dịch chuyển vật theo tay. Vật chỉ được đặt lại trước khi Replay hoặc bắt đầu vòng lặp.

## Kiểm tra

```bash
python3 -m unittest discover -s isaac_robot/tests -v
bash isaac_robot/run_isaac.sh --headless --smoke-steps 240
bash isaac_robot/run_isaac.sh --headless --demo-test --recording '/home/dhqg/Robot Arm/isaac_robot/recordings/verification_gripper_new.json'
bash isaac_robot/run_isaac.sh --headless --replay-test --recording '/home/dhqg/Robot Arm/isaac_robot/recordings/verification_gripper_new.json'
```

Bài thử kiểm tra vật có được nâng và đặt gần đích. Xem JSON kết quả để biết số đo thực tế. Kết quả chỉ áp dụng cho cảnh và vật mẫu này.

## Dựng lại

Các công cụ STEP dùng Open CASCADE 8 trong `.deps`, chạy bằng Python 3.12 của môi trường `sim`. Không thêm `.deps` vào Python Isaac Sim để tránh trộn hai bản USD.

```bash
PYTHONPATH=isaac_robot/.deps /home/dhqg/yes/envs/sim/bin/python isaac_robot/tools/read_step.py
PYTHONPATH=isaac_robot/.deps /home/dhqg/yes/envs/sim/bin/python isaac_robot/tools/prepare_stepper.py
PYTHONPATH=isaac_robot/.deps /home/dhqg/yes/envs/sim/bin/python isaac_robot/tools/profile_gripper.py
PYTHONPATH=isaac_robot/.deps /home/dhqg/yes/envs/sim/bin/python isaac_robot/tools/assemble_step.py
PYTHONPATH=isaac_robot/.deps /home/dhqg/yes/envs/sim/bin/python isaac_robot/tools/write_assembled_step.py
/home/dhqg/yes/envs/sim/bin/python isaac_robot/kinematics.py
/home/dhqg/isaacsim/isaac-sim-standalone-6.1.0-linux-x86_64/python.sh --no-ros-env isaac_robot/build_scene.py
```

Nguồn Fusion và script xuất cũ được giữ lại. Không cần xuất lại Fusion để chạy mô hình này.
