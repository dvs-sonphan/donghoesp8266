# Hướng Dẫn Kỹ Thuật: Đồng Hồ ESP8266 + Màn Hình TFT

Dự án này là một chiếc đồng hồ thông minh sử dụng vi điều khiển ESP8266 (NodeMCU v2 / Wemos D1 Mini), màn hình TFT màu (giao tiếp SPI), kết hợp cảm biến nhiệt độ DHT và đọc trực tiếp phần trăm pin Lipo thông qua chân ADC.

## I. Sơ Đồ Chân Kết Nối Phần Cứng (Wiring Diagram)

### 1. Màn Hình TFT (Ví dụ: TFT 1.44" / 1.8" / 2.0" / 2.4" dùng IC ST7789 hoặc ILI9341 - Giao Tiếp SPI)
*   **VCC**  ---> 3V3 (Trên ESP)
*   **GND**  ---> GND (Trên ESP)
*   **CS**   ---> D0 (GPIO 16) - *Được cấu hình lại trong platformio.ini tránh xung đột Boot*
*   **RST**  ---> D1 (GPIO 5)
*   **DC/RS** ---> D2 (GPIO 4)
*   **MOSI** ---> D7 (GPIO 13 - Hardware SPI)
*   **SCK**  ---> D5 (GPIO 14 - Hardware SPI)
*   **LED/BLK** ---> 3V3 (Hoặc nối vào 1 chân GPIO xuất xung PWM để chỉnh độ sáng)

### 2. Cảm Biến Nhiệt Độ ẩm DHT (DHT21 / AM2301)
*   **VCC (+)** ---> 3V3
*   **GND (-)** ---> GND
*   **DATA/OUT** ---> D4 (GPIO 2) 
*(Lưu ý: Đa số module DHT đã tích hợp sẵn điện trở Pull-up 10k giữa VCC và DATA, nếu dùng mắt cảm biến rời nằm trần, bạn phải hàn tay thêm 1 con trở 10k này vào)*

### 3. Nút bấm (Snooze / Reset Wi-Fi)
*   **Nút Bấm SNOOZE** ---> D3 (GPIO 0 - hay còn gọi là nút FLASH mặc định có sẵn trên mạch NodeMCU). Trong code bạn đang dùng nút này để Tắt báo thức và Giữ chặt để Reset Wi-Fi.

### 4. Còi Chíp (Buzzer) báo thức
*   **Chân Dương (+)** ---> D8 (GPIO 15)
*   **Chân Âm (-)** ---> GND

### 5. Cảm biến Mức Pin (Đọc Áp Lithium 4.2V qua A0)
Do chân A0 của ESP8266 trên mạch NodeMCU chỉ chịu được tối đa 3.3V, tuyệt đối **KHÔNG kết nối Pin thẳng vào A0**. Bạn buộc phải hàn thêm một lớp phân áp thứ cấp:
*   **Cực Dương (+) Pin Lithium** ---> [Điện trở 100kΩ] ---> **Chân A0** (Trên mạch NodeMCU)
*   **Cực Âm (-) Pin Lithium** ---> **Chân GND** (Trên mạch NodeMCU)
*(Hệ số đọc dòng trong file main.cpp hiện tại đã được tính toán với độ rơi áp thực tế qua trở 100kΩ 0.1% này là 4.36).*

---

## II. Các Công Cụ Phần Mềm Cần Thiết (Software Tools)

Để có thể Compile (biên dịch) và Nạp Code cho mạch ESP8266, bạn cần:

1.  **Trình soạn thảo mã (IDE):**
    *   Tải và cài đặt [Visual Studio Code (VSCode)](https://code.visualstudio.com/).
    
2.  **Plugin Trình Biên Dịch:**
    *   Mở VSCode, vào mục *Extensions* (hoặc bấm `Ctrl+Shift+X`).
    *   Tìm kiếm và cài đặt Extension tên là **PlatformIO IDE** (logo con kiến). Chờ nó tự động tải các Core hệ thống về (có thể mất 5-10 phút).
    
3.  **Driver Máy Tính để nhận diện cổng USB:**
    *   Tùy thuộc vào con chip chuyển đổi USB-to-UART trên board mạch dán dưới đít mạch của bạn là gì, bạn cần tải Driver tương ứng:
        *   Nếu là chip chữ nhật dài (CH340): Tải driver **CH340**.
        *   Nếu là chip vuông nhỏ (CP2102): Tải driver **CP210x**.
