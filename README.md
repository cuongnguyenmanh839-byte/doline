# 🚗 XE DÒ LINE THÔNG MINH (DOLINE) — ESP32-C3 SUPERMINI

Firmware xe dò line tốc độ cao cho **ESP32-C3 SuperMini (ESP-IDF v5.5.5)** với **PID chống giật**, **tự tìm đường line về**, **dừng khi gặp vùng trắng**, **Cali 2 bước (Đen → Trắng) qua BLE NimBLE** lưu vĩnh viễn vào NVS Flash, đi kèm **App Android APK (`DOLINE_BLE.apk`)**.

---

## 📁 Cấu Trúc Thư Mục

```text
├── firmware/                 # Mã nguồn ESP32-C3 (ESP-IDF + PlatformIO)
│   ├── main/
│   │   ├── application/      # Máy trạng thái & thuật toán PID chống giật (app.c/h)
│   │   ├── hardware/
│   │   │   ├── line_sensor/  # 4 mắt dò line ADC1 + Cali 2 bước Đen/Trắng + NVS
│   │   │   ├── ble_cal/      # BLE NimBLE Peripheral (Nordic UART Service)
│   │   │   ├── mortor/       # Điều khiển 2 động cơ DC (LEDC PWM)
│   │   │   └── led/          # Đèn LED hồng ngoại & LED trắng
│   │   ├── board_config.h    # Khai báo chân GPIO
│   │   └── main.c
│   ├── platformio.ini
│   └── sdkconfig.defaults    # Tối ưu Flash (~398 KB)
├── app_ble/
│   ├── android/              # Mã nguồn App Android (Java/Gradle, SDK 34)
│   └── web/ble_cal_app.html  # Bản Web BLE (Chrome/Edge)
├── release/
│   ├── DOLINE_BLE.apk        # File cài đặt Android APK (22.6 KB)
│   └── doline_esp32c3.bin    # Firmware đã biên dịch sẵn (~398 KB)
├── tools/
│   ├── esp_tool.ps1          # Công cụ Build / Flash / Monitor / Kiểm tra chân
│   ├── serial_monitor.py     # Serial Monitor (pyserial)
│   └── esp.sh                # Script cho Linux
├── docs/
│   ├── pin_out.md            # Sơ đồ chân & đấu nối phần cứng
│   └── CHANGELOG.md
└── README.md
```

---

## 🚀 Hướng Dẫn Nhanh

1. **Biên dịch / Nạp / Xem Log:** Mở ô **Run and Debug** → chọn chức năng (`Biên dịch`, `Nạp`, `Nạp + Xem Log`, `Kiểm tra chân`) → bấm **▶️**.
2. **Cài App Android:** Copy [release/DOLINE_BLE.apk](release/DOLINE_BLE.apk) sang điện thoại để cài.
3. **Cali 2 bước trên sân:**
   - Kết nối BLE tới **`DOLINE_C3`**.
   - **Bước 1:** Đặt 4 mắt lên **vạch ĐEN** → bấm **⬛ BƯỚC 1: LƯU MẪU LINE ĐEN**.
   - **Bước 2:** Đưa xe sang **vạch/nền TRẮNG** → bấm **⬜ BƯỚC 2: LƯU MẪU TRẮNG & LƯU FLASH**.
   - Bấm **▶ CHẠY XE** để chạy ngay!
