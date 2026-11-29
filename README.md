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
*   **LED/BLK** ---> **D6 (GPIO 12)** — firmware chỉnh độ sáng bằng PWM: 06–18h 100%, 18–22h 50%, 22–06h 10% (màn hình đồng hồ và báo thức luôn 100%). Nếu BLK vẫn nối 3V3 thì đèn luôn sáng tối đa, mọi thứ khác vẫn chạy.

### 2. Cảm Biến Nhiệt Độ ẩm DHT (DHT21 / AM2301)
*   **VCC (+)** ---> 3V3
*   **GND (-)** ---> GND
*   **DATA/OUT** ---> D4 (GPIO 2) 
*(Lưu ý: Đa số module DHT đã tích hợp sẵn điện trở Pull-up 10k giữa VCC và DATA, nếu dùng mắt cảm biến rời nằm trần, bạn phải hàn tay thêm 1 con trở 10k này vào)*
*   **Quan trọng:** D4/GPIO2 là chân strapping — phải ở mức CAO lúc cấp nguồn. Nếu cắm điện mà mạch không chạy (log `boot mode:(2,7)` / `Fatal exception 0`) nhưng nhấn RESET thì chạy: thêm trở **10k từ D4 lên 3V3** (hoặc dời DATA của DHT sang chân khác và sửa `DHTPIN`).

### 3. Nút bấm (Snooze / Reset Wi-Fi)
*   **Nút Bấm SNOOZE** ---> D3 (GPIO 0 - hay còn gọi là nút FLASH mặc định có sẵn trên mạch NodeMCU).
    *   Đang báo thức: chạm nút → tắt chuông. Màn đang tối: bấm → chỉ bật sáng 30 giây.
    *   1 bấm: Mè phản ứng (luân phiên: gọi, đi dạo, vuốt ve, nhảy ra vào, nhảy cao, chơi, đi ngang qua, nhảy tới lui, con bướm, vồ mồi, trốn tìm, rủ chơi, chạy vòng); Mè đang ngủ → chỉ giật tai, không thức; đang xem đồng hồ → về Mè.
    *   2 bấm nhanh: xem đồng hồ 20 giây rồi tự về Mè.
    *   Giữ 2 giây (Mè kêu "mew" báo hiệu) rồi thả: ru ngủ ⇄ đánh thức.
    *   Giữ **10 giây**: reset Wi-Fi.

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
    
2.  **Trình Biên Dịch (PlatformIO CLI — không cần plugin VSCode):**
    *   Cài: `uv tool install platformio` (hoặc `pipx install platformio`).
    *   Biên dịch đồng hồ: `pio run`
    *   Nạp code: `pio run -t upload` — Xem log: `pio device monitor`
    *   **Lần đầu (hoặc khi đổi hình Mè): nạp filesystem TRƯỚC** `pio run -t uploadfs` (~4 phút), rồi `pio run -t upload`.
        Filesystem chứa `data/me.pak` (hình Mè + quạt) và `data/alarms.json`, `data/location.json` (uploadfs ghi đè cả phân vùng — sửa 2 file này nếu muốn giữ báo thức/vị trí khác).
    *   Demo vẽ mèo Anh xám đen: `pio run -e cat -t upload` (ảnh sinh bởi `python3 tools/gen_cat.py`)
    *   Linux: cần quyền cổng serial: `sudo usermod -aG dialout $USER` rồi đăng nhập lại.
    
3.  **Driver Máy Tính để nhận diện cổng USB:**
    *   Tùy thuộc vào con chip chuyển đổi USB-to-UART trên board mạch dán dưới đít mạch của bạn là gì, bạn cần tải Driver tương ứng:
        *   Nếu là chip chữ nhật dài (CH340): Tải driver **CH340**.
        *   Nếu là chip vuông nhỏ (CP2102): Tải driver **CP210x**.

---

## III. Mè — mèo ảo trên màn hình

Màn hình mặc định là **Mè**, một con mèo Anh lông ngắn xám đen sống ở Đồng Nai. Mè tự sinh hoạt theo giờ trong ngày (dậy 5h, ăn sáng 7h, chơi, chải lông, ngủ trưa 12h, ăn tối 16h30, ngủ 23h; mỗi ngày lệch ngẫu nhiên ±15 phút).

**Quạt của Mè.** Phía trên màn hình luôn có một chiếc quạt; mỗi ngày một mẫu: quạt treo tường (quay qua lại, có dây kéo và 3 đèn số), quạt trần (núm vặn số 0–3), quạt bàn trên kệ (quay qua lại, phím số), quạt hộp (lá chắn tròn xoay). Quạt tự bật theo **chỉ số nóng bức** (nhiệt độ + độ ẩm DHT21 trong phòng; DHT hỏng thì dùng thời tiết ngoài trời):

| Cảm giác nóng (°C) | Quạt |
|---|---|
| < 29 | tắt |
| 29 – 33 | số 1 (cánh quay chậm, thấy rõ cánh) |
| 33 – 38 | số 2 (cánh mờ) |
| ≥ 38 | số 3 (thành đĩa mờ) |

(chống nhảy số: chỉ giảm số khi thấp hơn ngưỡng 1 °C, đổi số tối đa 1 lần/phút)

Mè rất thích quạt: khi quạt vừa bật, Mè ngước nhìn; khi gió thổi tới (quạt quay qua lại hướng vào Mè, hoặc quạt trần/hộp luôn thổi), tai và lông đỉnh đầu bay phất phơ, ria mép bị thổi lệch, mắt híp lại sung sướng — quạt càng mạnh, lông bay càng nhanh; thỉnh thoảng Mè há miệng "aaa" vào quạt. Trời quá nóng (≥ 35 °C) Mè thích nằm dài hơn ngồi.

**Điều khiển Mè qua Wi-Fi:** mở `http://<IP đồng hồ>/me` (IP hiện trên màn hình khi khởi động; trang báo thức có liên kết "Điều khiển Mè").
- Nút cho bé: Gọi Mè 📣 · Vuốt ve 🤚 (gừ gừ, nhồi bột) · Cho ăn 🐟 · Chơi 🧶 · Ru ngủ 😴 · Đánh thức ☀️ — Mè tự đi tới tư thế phù hợp (nằm → ngồi…) rồi làm, sau đó "nghe lời" 2 phút (ru ngủ: 20 phút) rồi về lịch sinh hoạt; "Để Mè tự chơi" bỏ giữ ngay.
- Mè đứng 4 chân và di chuyển **quay ngang** (đi trái thì mặt quay trái): Đi dạo 🐾 (tới bụi cỏ rồi về) · Nhảy cao ⬆️ · Nhảy tới lui ↔️ · Nhảy ra vào 🦘 (nhảy ra khỏi màn hình, nhảy vào từ phía bên kia) · Chạy vòng 💨 · Đi ngang qua 🚶 · Vồ mồi 🐭 · Trốn tìm 🙈 · Rủ chơi 🎾 · Con bướm 🦋. Mè cũng tự làm các trò này trong giờ chơi.
- Quạt: tự động theo nóng bức / tắt / số 1–3; mẫu quạt theo ngày hoặc chọn cố định.
- Tiếng kêu (còi D8): meo, mew, rừ-ừ, gừ gừ, ngáp, măm măm, hắt xì, giật mình, "aaa" vào quạt (rung theo tốc độ cánh). Mè tự kêu đúng lúc (ngáp, ăn, hắt xì, "aaa" quạt; thỉnh thoảng meo khi nhìn lên, tối đa 1 lần/3 phút), không tự kêu trong giờ yên lặng (mặc định 21:00–07:00). Âm lượng 3 mức (độ rộng xung — rõ nhất với còi thụ động).
- Màn hình & pin: độ sáng đèn nền theo buổi; **giảm sáng khi Mè ngủ** (mặc định 20%); tùy chọn **tắt màn khi Mè ngủ đêm**; nút "Tắt màn" (nhấn nút trên đồng hồ để bật lại). LCD tốn điện ở đèn nền, màu nền sáng/tối gần như không ảnh hưởng.
- Cài đặt lưu ở `/me.json` trên LittleFS. API: `GET /api/me` (trạng thái), `GET /api/me/clips`, `POST /api/me` với `{"act":"feed"}`, `{"clip":"sit_sneeze"}`, `{"fan":2|"auto"}`, `{"model":1|"auto"}`, `{"sound":"meow"}`, `{"screen":"me"|"clock"|"off"}`, `{"cfg":{...}}`.

**Lệnh Serial (115200, kiểm thử):** `me stat` · `me play <clip>` (vd `sit_breeze_L`) · `me fan 0-3|auto` · `me model 0-3|auto` · `me act feed` · `me snd meow` · `btn` / `btn2` / `btnhold` (giả lập 1 bấm / 2 bấm / giữ 2 s) · `sys` (heap, stack, loop dài nhất, NTP, LittleFS – xem `docs/me_esp8266_resource_audit_checklist.md`).

**Sửa hình Mè / quạt:** mã vẽ ở `tools/pet/` (`catmodel.py`, `poses.py`, `clips.py`, `fans.py`).
```
python3 tools/pet/build_assets.py --preview /tmp/pv   # sinh data/me.pak + src/me/MeAssets.h (+ GIF xem trước)
python3 tools/pet/test/run_tests.py                   # kiểm thử: giải mã bit-exact + mô phỏng 7 ngày
pio run -t uploadfs && pio run -t upload               # nạp cả hai (phiên bản phải khớp, nếu không firmware chạy chế độ chỉ đồng hồ)
```

