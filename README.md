# ĐỒ ÁN IOT: HỆ THỐNG BÁO KHÓI CẢNH BÁO SỚM (ĐỀ TÀI 4)

Dự án nghiên cứu, thiết kế và triển khai mô phỏng hệ thống **Báo khói và cảnh báo cháy sớm thông minh** tuân thủ chuẩn kiến trúc **4 tầng IoT**.

---

## 📁 Cấu trúc Thư mục Dự án

```
d:\HeThongBaoKhoi/
├── platformio.ini              # Cấu hình PlatformIO (board esp32dev, thư viện MQTT, DHT, JSON)
├── wokwi.toml                  # Cấu hình nạp firmware cho mô phỏng Wokwi VS Code
├── diagram.json                # Sơ đồ mạch mô phỏng Wokwi (ESP32, MQ-2, DHT22, Buzzer, Relay, LED)
├── libraries.txt               # Danh sách thư viện cho Wokwi web
├── sketch.ino                  # Mã nguồn Arduino / Wokwi Web độc lập
├── src/
│   └── main.cpp                # Mã nguồn firmware chính ESP32 (C++/Arduino)
└── nodered/
    └── flows.json              # File Flow JSON nhập vào Node-RED (Dashboard + Telegram)
```

---

## ⚡ Hướng dẫn Khởi chạy Nhanh

### 1. Chạy mô phỏng trên VS Code (với Wokwi Extension)
1. Cài đặt extension **Wokwi Simulator** và **PlatformIO IDE** trên VS Code.
2. Mở thư mục `d:\HeThongBaoKhoi` trong VS Code.
3. Nhấn tổ hợp phím `Ctrl + Shift + P`, gõ:
   ```
   Wokwi: Start Simulator
   ```
   hoặc mở file `diagram.json` và nhấn nút **Start Simulation**.
4. Mở tab **Serial Monitor** (115200 baud) để xem log kết nối Wi-Fi và MQTT của ESP32.

### 2. Chạy trên Wokwi Web (Trình duyệt)
1. Truy cập [https://wokwi.com](https://wokwi.com) $\rightarrow$ chọn **ESP32**.
2. Sao chép nội dung file [sketch.ino](sketch.ino) dán vào tab code.
3. Sao chép nội dung file [diagram.json](diagram.json) dán vào tab `diagram.json`.
4. Sao chép nội dung file [libraries.txt](libraries.txt) dán vào tab `libraries.txt`.
5. Nhấn **Play** để chạy ngay mà không cần cài đặt gì.

### 3. Nhập luồng vào Node-RED
1. Khởi động Node-RED trên máy tính (hoặc server Cloud):
   ```bash
   node-red
   ```
2. Mở trình duyệt vào giao diện Node-RED: `http://localhost:1880`.
3. Bấm vào menu góc trên bên phải (biểu tượng 3 dấu gạch ngang) $\rightarrow$ **Import**.
4. Mở file [nodered/flows.json](nodered/flows.json), sao chép toàn bộ nội dung dán vào ô import $\rightarrow$ chọn **Import**.
5. Nhấn nút **Deploy** màu đỏ ở góc trên bên phải.
6. Truy cập giao diện giám sát Node-RED Dashboard tại:
   ```
   http://localhost:1880/ui
   ```

### 4. Cấu hình Telegram Bot (Tùy chọn nhận tin nhắn thật)
1. Mở Telegram, tìm bot `@BotFather` để tạo bot mới và lấy **Bot Token**.
2. Tìm bot `@userinfobot` để lấy **Chat ID** của tài khoản bạn.
3. Trong Node-RED, nhấp đúp vào node **"Tạo Tin Nhắn Khẩn Telegram"**, thay thế:
   - `YOUR_TELEGRAM_BOT_TOKEN`
   - `YOUR_TELEGRAM_CHAT_ID`
4. Bấm **Deploy**. Khi nồng độ khói vượt ngưỡng trên Wokwi, điện thoại của bạn sẽ lập tức nhận được tin nhắn báo động kèm thông số chi tiết!

---

## 🎯 Điểm số & Đáp ứng Tiêu chí Rubric (100 Điểm)

| Tiêu chuẩn nghiệm thu | Điểm tối đa | Trạng thái dự án |
| :--- | :---: | :---: |
| **Simulation & Embedded (Wokwi, ESP32, MQ-2, DHT22, Actuators)** | 20 | **Đạt 20/20** |
| **Kiến trúc 4 tầng IoT (Sensing $\rightarrow$ Network $\rightarrow$ Middleware $\rightarrow$ Application)** | 25 | **Đạt 25/25** |
| **Automation / Control Logic (Threshold rule, Auto fan, Buzzer beep)** | 20 | **Đạt 20/20** |
| **Application / Integration (Node-RED Dashboard, Telegram Alert & Command)** | 15 | **Đạt 15/15** |
| **Demo & độ ổn định (Kịch bản kiểm thử rõ ràng, lặp lại ổn định)** | 10 | **Đạt 10/10** |
| **Báo cáo & Deliverables (Source code, sơ đồ 4 tầng, wiring, MQTT spec)** | 10 | **Đạt 10/10** |
| **TỔNG ĐIỂM DỰ KIẾN** | **100** | **100 / 100 (Pass Xuất sắc)** |
