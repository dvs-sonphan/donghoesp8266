# Đặc tả Kỹ thuật & Sư phạm v2.2 — Đồng Hồ, Mè & Tập Viết Cùng Mè (Giáo trình VNCH trước 1975 · ESP8266 Hiện Có + Công Cụ & Lõi Rust)

**Phiên bản:** 2.2 (Handoff-ready cho Coding Agent — bám sát phần cứng ESP8266 hiện tại)  
**Đối tượng sử dụng:** Bé 5 tuổi (Việt Nam — bậc Đồng Ấu / vỡ lòng chuẩn bị vào Lớp Năm, tương đương Lớp 1)  
**Kênh điều khiển chính:** Qua **Web Wi-Fi** trên điện thoại/máy tính của bố mẹ (`/write`, `/me`, `/`)  
**Phần cứng mục tiêu:** **Giữ nguyên 100% mạch ESP8266 NodeMCU v2 đang có** (không thay board, không hàn thêm linh kiện)  
**Kiến trúc ngôn ngữ:** **Rust cho toàn bộ lõi sư phạm, trình sinh dữ liệu/asset, kiểm thử & giả lập PC** + **Firmware C++/PlatformIO siêu mỏng trên ESP8266** *(xem lý do kỹ thuật ở mục §1.1)*  
**Kế hoạch triển khai theo từng mốc:** [rust_migration_plan.md](rust_migration_plan.md)  
**Tài liệu nền v1.0:** [README.md](../README.md) · [me_autonomous_cat_spec.md](me_autonomous_cat_spec.md) · [me_esp8266_resource_audit_checklist.md](me_esp8266_resource_audit_checklist.md)

---

## 1. Phần cứng hiện tại & Thực tế kiến trúc Rust trên ESP8266

### 1.1. Vì sao kiến trúc là “Rust lõi & công cụ + Firmware mỏng C++ trên ESP8266”
Khi giữ nguyên board **ESP8266 NodeMCU v2 (Xtensa LX106)** đang có:
- Trong hệ sinh thái Rust hiện nay, `esp8266-hal` đã **ngừng phát triển (deprecated)**, **không có stack Wi-Fi / TCP-IP / HTTP** cho ESP8266, và target `xtensa-esp8266-none-elf` đã bị loại khỏi các bản Rust mới (1.81+) cũng như `espflash`.
- Hệ thống **bắt buộc cần Wi-Fi + Web Server (`/write`, `/me`, `/`) + NTP + Open-Meteo + LittleFS** đang chạy rất ổn định trên PlatformIO/Arduino ESP8266 (heap ổn định ~27–29 KB, 0 crash).

Do đó, đặc tả này chốt kiến trúc **thực tế, ổn định tuyệt đối trên mạch đang có, không rơi vào bẫy toolchain hỏng**:
1. **Toàn bộ tầng tri thức, công cụ & giả lập viết 100% bằng Rust** (thay thế hoàn toàn Python ở `tools/pet/`):
   - `crates/vnch-writing` (`#![no_std]`): Nguồn chân lý duy nhất (Single Source of Truth) cho toàn bộ giáo trình VNCH trước 1975, tọa độ nét chữ vector, kiểm chứng hình học tự động (chống viết ngược), phân rã Unicode tiếng Việt, toán nghiêng 15° và máy trạng thái phiên học.
   - `crates/me-core` (`#![no_std]`): Port logic Mè & bộ giải mã `MEPK/MEC2` để kiểm thử bit-exact trên PC và sẵn sàng cho tương lai nếu sau này đổi sang ESP32-C3/S3.
   - `tools/vnch-codegen` (Rust CLI): Biên dịch dữ liệu từ `crates/vnch-writing` thành bảng hằng số `PROGMEM` siêu gọn `src/write/VnchData.h` (~5–8 KB Flash, **0 byte RAM**) và sinh asset Mè (`data/me.pak` + `src/me/MeAssets.h`).
   - `tools/desktop-sim` (Rust): Giả lập trực quan màn hình **240×320** thật trên PC + mở Web UI `/write` thật tại `http://localhost:8080/write` để bố mẹ duyệt nét chữ & trải nghiệm trước khi nạp xuống ESP8266.
2. **Firmware trên ESP8266 (`src/write/` + tích hợp tối thiểu vào `src/main.cpp`):**
   - Giữ nguyên toàn bộ nền tảng Wi-FiManager, NTP xoay vòng, Open-Meteo HTTP, DHT21, LittleFS, `TFT_eSPI` (SPI 10 MHz), báo thức và Mè (`data/me.pak`).
   - Thêm module `src/write/` mỏng (~350–450 dòng C++ thuần, 0 malloc trong vòng vẽ) đọc trực tiếp bảng `PROGMEM` do Rust sinh ra (`VnchData.h`) để diễn hoạt nét chữ trên ô ly, kết nối với `me.act(...)` khi thưởng cá 🐟.

### 1.2. Phần cứng cố định (không thay đổi dây nối)
Theo [README.md](../README.md) và [platformio.ini](../platformio.ini):
- **MCU:** NodeMCU v2 (ESP-12E, 4 MB Flash: `eagle.flash.4m3m.ld` = 1 019 KB sketch + 3 048 KB LittleFS, CPU 160 MHz).
- **Màn hình:** TFT **ST7789 240×320** (RGB565, `TFT_BGR`, `TFT_INVERSION_ON`, SPI **10 MHz**): `CS=D0(16)`, `RST=D1(5)`, `DC=D2(4)`, `MOSI=D7(13)`, `SCK=D5(14)`, `BLK=D6(12)` PWM 1 kHz.
- **Cảm biến:** DHT21 tại `D4(2)` (đọc mỗi 3 s).
- **Nút bấm:** `D3(0)` (FLASH button, `INPUT_PULLUP`).
- **Còi buzzer:** `D8(15)` (điều khiển qua `MeSoundOut` glide non-blocking).
- **Pin Lithium:** `A0` qua trở 100 kΩ (hệ số 4.36).

### 1.3. Ngân sách tài nguyên bắt buộc trên ESP8266
Đối chiếu baseline đã đo trong [me_esp8266_resource_audit_checklist.md](me_esp8266_resource_audit_checklist.md):

| Tài nguyên | Hiện trạng (Baseline) | Giới hạn cho phép sau khi thêm Tập viết | Chiến lược đảm bảo |
|---|---:|---:|---|
| **Firmware Flash** | 537 KB / 1 019 KB (còn 482 KB) | ≤ 600 KB (tăng ≤ 65 KB) | Dữ liệu nét chữ + trang `/write` đặt hết trong `PROGMEM` |
| **RAM tĩnh (`.data+.bss`)** | 47.3 KB / 81.9 KB | ≤ 49.5 KB (tăng ≤ 2.2 KB) | Không cấp phát framebuffer; buffer vẽ dùng biến stack nhỏ |
| **Free Heap khi chạy** | ~27.1 KB (min 23.4 KB) | ≥ 24.0 KB khi rảnh, min ≥ 20.0 KB lúc phục vụ Web | Không dùng `String` dài, không `malloc` trong vòng vẽ; giới hạn body POST ≤ 3 072 B |
| **LittleFS** | 2 768 KB / 3 048 KB (còn 280 KB) | Tăng ≤ 8 KB (`write_cfg.json` + `write_prog.json`) | **Không sửa `data/me.pak`** → không phải `uploadfs` 4 phút khi cập nhật tập viết! |
| **Render SPI 10 MHz** | Full redraw ~220 ms | Tick vẽ nét incremental ≤ 15 ms/frame | Chỉ vẽ nền ô ly 1 lần khi đổi bài; mỗi tick chỉ vẽ thêm đoạn nét mới (2–4 px) |

---

## 2. Triết lý & Giáo trình Tập Viết VNCH trước 1975

### 2.1. Nguồn cảm hứng & Nguyên tắc sư phạm
Tham khảo hệ thống giáo dục Tiểu học miền Nam trước năm 1975 (Bộ Quốc gia Giáo dục / Trung Tâm Học Liệu): **Lớp Đồng Ấu** (vỡ lòng, 5 tuổi) → **Lớp Năm** (Lớp 1, đổi tên Lớp Một từ ~1970); các sách *Vần Quốc Ngữ*, *Em Học Vần Lớp Năm*, *Quốc Văn Tập Độc*, *Tập Viết Lớp Năm*.

Nguyên tắc cốt lõi:
1. **Màn hình là “Bảng mẫu ô ly động + Bạn học Mè”**, bé vẫn viết trên **bảng con / vở 4 ô ly thật** bằng phấn hoặc bút chì.
2. **Học theo ngữ âm & hình nét (từ dễ đến khó)** — không học thuộc A–B–C máy móc; học đến phụ âm nào **ghép ngay thành tiếng có nghĩa gần gũi miền Nam** (*ba, má, bà, bé, cá, nhà, gà, đi, Mè…*).
3. **Chống viết ngược chiều từ buổi đầu:** luôn nhấp nháy điểm đặt bút, vẽ chậm từng nét theo đúng chiều chuẩn Tiểu học Việt Nam.
4. **Dáng chữ chân phương xưa:** chuyển đổi tức thì trên Web giữa **Chữ đứng (0°)** (cho bé 5 tuổi mới vỡ lòng) và **Chữ nghiêng (~15°)** (kiểu chữ viết tay miền Nam trước 1975).
5. **Kỷ luật nhẹ nhàng (Nhân bản – Không áp lực):** phiên học ngắn **5 phút viết / 1 phút nghỉ** (tối đa 10–15 phút/buổi), khen thưởng tích cực bằng cá 🐟 và clip Mè ăn mừng sẵn có; không có điểm trừ hay hình phạt.

### 2.2. Lộ trình 6 Chặng (Hardcoded Curriculum Dataset trong `crates/vnch-writing`)

#### Chặng 0 — `STAGE_STROKES`: 13 Nét cơ bản (Lớp Đồng Ấu)
| ID | Tên tiếng Việt | Hướng bút bắt buộc |
|---|---|---|
| `S01` | Nét sổ thẳng | Trên → dưới, dừng đúng đường kẻ 1 |
| `S02` | Nét ngang | Trái → phải |
| `S03` | Nét xiên phải | Trên-phải → dưới-trái |
| `S04` | Nét xiên trái | Trên-trái → dưới-phải |
| `S05` | Nét cong hở phải | Dưới đường kẻ 3 → vòng **ngược chiều kim đồng hồ** |
| `S06` | Nét cong hở trái | Vòng xuôi chiều kim đồng hồ |
| `S07` | Nét cong kín | Đặt dưới đường kẻ 3 bên phải → vòng **ngược chiều kim đồng hồ** khép kín |
| `S08` | Nét móc xuôi | Giữa ô ly đi lên cong chạm đường kẻ 3 → sổ thẳng xuống |
| `S09` | Nét móc ngược | Sổ thẳng từ đường kẻ 3 → cong đáy hất lên đường kẻ 2 |
| `S10` | Nét móc hai đầu | Nối liền móc xuôi + móc ngược |
| `S11` | Nét khuyết trên | Cao 5 ô ly, vòng đỉnh rộng 1 ô ly → sổ thẳng xuống đường kẻ 1 |
| `S12` | Nét khuyết dưới | Sổ xuống -3 ô ly → vòng trái cắt đường kẻ 1 hất lên |
| `S13` | Nét thắt | Vòng thắt nhỏ mềm mại ở đỉnh/thân |

#### Chặng 1 — `STAGE_VOWELS`: Nguyên âm đơn & 5 dấu thanh (*Em Học Vần* mở đầu)
- Thứ tự bài: `o`, `ô`, `ơ`, `a`, `ă`, `â`, `i`, `u`, `ư`, `e`, `ê`, `y`.
- 5 dấu thanh (vẽ độc lập ở Chặng 1 và tự động ghép trên chữ ở các chặng sau): `T_SAC` (`´`), `T_HUYEN` (`` ` ``), `T_HOI` (`̉`), `T_NGA` (`~`), `T_NANG` (`.`).

#### Chặng 2 — `STAGE_DIGITS`: Chữ số `0–9`
- Thứ tự sư phạm (dễ → khó): `1`, `7`, `4`, `0`, `6`, `9`, `2`, `3`, `5`, `8` (cao 2 ô ly, rộng 1 ô ly).

#### Chặng 3 — `STAGE_CONSONANTS`: Phụ âm đơn & Tiếng vỡ lòng Nam Bộ (*Em Học Vần*)
- **3A (Nhóm mở đầu):** `b`, `m`, `c`, `t`, `n` + tiếng ghép: `ba`, `bà`, `bé`, `má`, `mè`, `cá`, `cô`, `tô`, `ta`, `na`, `nơ`.
- **3B (Nhóm cong + sổ):** `d`, `đ`, `p`, `q` + tiếng ghép: `da`, `dê`, `đi`, `đá`, `đỏ`, `pô`.
- **3C (Nhóm nét khuyết):** `l`, `h`, `k`, `g` + tiếng ghép: `lá`, `lê`, `hồ`, `hà`, `kẻ`, `kỳ`, `gà`, `gỗ`.
- **3D (Nhóm nét kết hợp):** `r`, `s`, `v`, `x` + tiếng ghép: `ra`, `rổ`, `sa`, `sẻ`, `vở`, `về`, `xe`, `xô`.

#### Chặng 4 — `STAGE_DIGRAPHS`: Phụ âm ghép đôi & ghép ba (Lớp Năm)
- 10 phụ âm ghép đôi: `ch`, `gh`, `gi`, `kh`, `ng`, `nh`, `ph`, `qu`, `th`, `tr`.
- 1 phụ âm ghép ba: `ngh`.
- Từ & cụm ngắn thực hành: `chó`, `chú`, `ghế`, `gió`, `khế`, `ngủ`, `nhà`, `phở`, `quê`, `thỏ`, `trẻ`, `nghỉ`, `ba má`, `bà bế bé`, `bé vẽ Mè`.

#### Chặng 5 — `STAGE_CUSTOM`: Từ tùy chỉnh do bố mẹ nhập qua Web
- Nhập chuỗi UTF-8 tiếng Việt (1–8 ký tự, ví dụ tên bé, `Mè`, `ba má`).
- Hệ thống tự động phân rã Unicode (chữ cái gốc + mũ/móc + dấu thanh), xếp ngang trên 1 dòng ô ly, tự chọn tỉ lệ ô ly vừa màn 240 px, vẽ lần lượt từng con chữ rồi chấm mũ/dấu thanh cuối cùng.

### 2.3. Hai lối đánh vần lịch sử (chạy trên trình duyệt Web `/write`)
Mỗi bài học có chuỗi hướng dẫn đọc qua **Web Speech API (`vi-VN`)** trên điện thoại bố mẹ (0 đồng phần cứng, không tốn GPIO):
- **Lối Sau 1956 (mặc định — Nghị định Bộ QGGD):** đọc phụ âm theo âm vị (*“Chữ ba: bờ, a, ba”*; *“Chữ cá: cờ, a, ca, sắc, cá”*).
- **Lối Trước 1956 (cổ điển):** đọc theo tên mẫu tự gốc Pháp (*“Chữ ba: bê, a, ba”*; *“Chữ mẹ: em, e, me, nặng, mẹ”*).

---

## 3. Trải nghiệm màn hình TFT 240×320 & Tích hợp Mè trên ESP8266

### 3.1. Chế độ màn hình (`ScreenMode` trong `src/main.cpp`)
```cpp
enum ScreenMode { SCREEN_ME, SCREEN_CLOCK, SCREEN_WRITE };
```
- `SCREEN_ME` vẫn là mặc định sau khởi động.
- `SCREEN_WRITE` kích hoạt từ Web `/write` (hoặc nút D3 khi bố mẹ muốn: xem §3.4).
- Báo thức (`isAlarmRinging`) luôn ưu tiên cao nhất; khi tắt chuông sẽ quay về màn hình trước đó.
- Đèn nền khi đang ở `SCREEN_WRITE`: luôn sáng rõ (`blDay` hoặc tối thiểu 80%) để bảo vệ mắt bé khi tập viết.

### 3.2. Bố cục màn hình `SCREEN_WRITE` (240×320 dọc)

```text
┌────────────────────────┐ y = 0
│ 🐟 🐟 🐟 ○ ○   [03:20] │  Header (36 px): tiến độ cá (3..8) + đồng hồ phiên
├────────────────────────┤ y = 36
│ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄ │  Đường kẻ 5 (b, h, k, l)
│ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄ │  Đường kẻ 4 (d, đ)
│ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄ │  Đường kẻ 3 (đỉnh thân chữ 2 ô: a, o, c)
│ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄ │  Đường kẻ 2
│ ══════════════════════ │  Đường kẻ 1 (ĐẬM 2px — mặt đất chữ đứng)
│ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄ │  Đường kẻ -1
│ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄ │  Đường kẻ -2 (p, q)
│ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄ │  Đường kẻ -3 (đáy g, y)
├────────────────────────┤ y = 288
│  ● ○ ○        [Đứng]   │  Footer tối giản (32 px): chấm màu nét + dáng chữ
└────────────────────────┘ y = 320
```

- **Bảng màu vở học trò xưa (RGB565):**
  - Giấy ngà: `#FDF8EC`
  - Đường kẻ ô ly mảnh: `#C2D4E6` · Đường kẻ nền 1 đậm: `#5D7FA0`
  - Chữ mẫu mờ (ghost): `#D6E1EC`
  - Nét vẽ theo cấu hình:
    - `multi` (mặc định): Nét 1 `#1B5E9E` (xanh dương), Nét 2 `#D96B27` (cam), Nét 3 `#2E8B57` (xanh lá), Dấu phụ/thanh `#C83232` (đỏ).
    - `purple`: Mực tím cổ điển `#4B2A7B`.
    - `blue`: Xanh mực học trò `#164A8A`.
  - Điểm đặt bút / đầu bút: chấm tròn đỏ `#E53935` bán kính 4 px.

### 3.3. Kỹ thuật vẽ mượt trên SPI 10 MHz (không nhấp nháy, không tốn RAM)
1. **Vẽ nền 1 lần:** Khi đổi bài hoặc lặp vòng mới, vẽ nền giấy ngà + lưới 8 ô ly + chữ mẫu mờ (`ghost`) **1 lần duy nhất** (~60–90 ms).
2. **Vẽ tăng dần (Incremental Stroke):** Mỗi tick `30 ms`:
   - Xóa chấm đầu bút cũ bằng cách tô lại màu nét tại đúng tâm điểm cũ (không phải vẽ lại lưới ô ly!).
   - Tiến đầu bút thêm `1–2 px` (tốc độ `slow`) hoặc `2–3 px` (tốc độ `med`) bằng `tft.fillCircle(x, y, 2, color)` (độ dày nét ~5 px).
   - Chi phí SPI mỗi tick chỉ ~1–3 ms → hoàn toàn không làm lag Web Server `/write` hay tiếng kêu còi D8!
3. **Chế độ Tập nhớ (`memory = true`):** Vẽ đầy đủ chữ mẫu trong `5000 ms`, sau đó vẽ lại nền ô ly trống + biểu tượng `?` nhỏ ở góc trên phải để bé tự nhớ viết ra bảng con; bố mẹ bấm `Hiện mẫu` trên Web để hiển thị lại đối chiếu.

### 3.4. Tích hợp Mè & Nút vật lý D3 trong chế độ Tập viết
- **Mục tiêu cá 🐟:** mặc định 5 cá (chọn 3 / 5 / 8 trên Web).
- **Khi bố mẹ bấm `⭐ Khen bé (+1 🐟)` trên Web** (hoặc cho bé tự bấm **1 lần nút D3** trên mạch sau khi bố mẹ khen):
  - Còi D8 phát tiếng khen vui (`SND_TRILL` hoặc âm `SND_REWARD` mới).
  - Header vẽ sáng thêm 1 hình cá 🐟.
- **Khi đầy thanh cá:**
  - Tự động tạm chuyển sang `SCREEN_ME` trong `15–20 giây` và gọi `me.act(...)` luân phiên 1 trong các clip có sẵn trong `me.pak`: `feed`, `jump`, `butterfly`, `pounce`, `bow`, `zoom`! (**0 KB** asset thêm cho Mè!).
  - Kết thúc ăn mừng: tự quay về `SCREEN_WRITE`, reset thanh cá và tự động sang bài kế tiếp (hoặc lặp lại nếu bố mẹ đang khóa bài).
- **Nhịp học Micro-Pomodoro (mặc định 5 phút học / 1 phút nghỉ):**
  - Hết hiệp: còi báo nhẹ, chuyển sang `SCREEN_ME` với `me.act("walk")` / `sit_stretch` trong 60 giây nhắc bé nghỉ mắt, thả lỏng tay.
- **Hành vi nút D3 khi đang ở `SCREEN_WRITE`:**
  - **1 bấm:** Khen bé (`+1 🐟`).
  - **2 bấm nhanh:** Chuyển sang bài kế tiếp.
  - **Giữ 2 giây:** Thoát chế độ tập viết, về `SCREEN_ME`.
  - *(Giữ 10 giây vẫn là Reset Wi-Fi như cũ).*

---

## 4. Định dạng dữ liệu nét chữ (Rust sinh → C++ `PROGMEM` tiêu thụ)

### 4.1. Hệ tọa độ chuẩn ô ly (số nguyên thuần, 0 float)
- `UNIT = 32` (1 ô ly = 32 đơn vị `i16`, gốc `y = 0` tại đường kẻ ngang 1):
  - Cao 2 ô (`o, a, c, e, i, m, n, u, v, x`, số `0–9`): `y = 64`
  - Cao 3 ô (`t`): `y = 96`
  - Cao 4 ô (`d, đ`): `y = 128`
  - Cao 5 ô (`b, h, k, l`): `y = 160`
  - Xuống dưới 2 ô (`p, q`): `y = -64`
  - Xuống dưới 3 ô (`g, y`): `y = -96`
- **Biến đổi nghiêng 15° kiểu xưa (cùng công thức ở cả Rust lẫn C++):**
  ```c
  static inline int16_t applySlantX(int16_t x, int16_t y, uint8_t slantDeg) {
    return slantDeg ? (int16_t)(x + ((int32_t)y * 27) / 100) : x;
  }
  ```

### 4.2. Cấu trúc sinh ra trong `src/write/VnchData.h` (tự động bởi `tools/asset-builder`)
Không sửa tay `src/write/VnchData.h`! File này được sinh tự động từ `crates/vnch-writing` với `PROGMEM`:
```cpp
// Generated by Rust tools/asset-builder - DO NOT EDIT MANUALLY
enum VnchSegOp : uint8_t { OP_MOVE = 0, OP_LINE = 1, OP_QUAD = 2 };
struct VnchSeg { uint8_t op; int16_t x1, y1, x2, y2; };       // 9 bytes trong PROGMEM
struct VnchStroke { uint16_t segOff; uint8_t segCount; uint8_t kind; };
struct VnchGlyph {
  uint16_t codepoint;    // ASCII / mã nội bộ cho S01..S13, T_SAC..T_NANG
  int16_t advance;       // bước tiến ngang (đơn vị 1/32 ô ly)
  int16_t accentX, accentY; // điểm neo dấu thanh
  uint16_t strokeOff;
  uint8_t strokeCount;
};
struct VnchLesson {
  const char* id;        // "S07", "o", "ba", "nha"...
  uint8_t stage;         // 0..4
  const char* text;      // UTF-8 hiển thị / phân rã ("ba", "má", "Mè"...)
  const char* hint;      // mô tả nét ngắn (cho Web)
  const char* spellPost56; // "bờ, a, ba"
  const char* spellPre56;  // "bê, a, ba"
};
```
**Ước tính dung lượng:** ~65 glyph × ~10 segment × 9 B ≈ **5.8 KB `PROGMEM`**, toàn bộ danh sách bài học ~4 KB `PROGMEM`, **0 byte RAM động**.

---

## 5. Giao diện Web Wi-Fi `/write` & REST API

### 5.1. Trang Web `/write` (`src/write/WriteWeb.h` lưu `PROGMEM`, có link qua lại với `/` và `/me`)
- **Thiết kế mobile-first** tối ưu cho bố mẹ bấm 1 tay trên điện thoại:
  1. **Cụm điều khiển buổi học:** nút lớn `⭐ Khen bé (+1 🐟)`, `🔁 Vẽ lại`, `⏭ Bài kế tiếp`, `🐱 Mè ăn mừng`, `☕ Nghỉ 1 phút`, `⏹ Về Mè`.
  2. **6 Tab giáo trình VNCH:** `Nét cơ bản` · `Nguyên âm & Dấu` · `Số 0–9` · `Phụ âm & Tiếng` · `Phụ âm ghép` · `Gõ từ tự do` (nhập tên bé, `ba`, `má`, `Mè`…).
  3. **Tùy chọn nhanh:** `Đứng (0°) / Nghiêng (15°)` · `Đa màu / Mực tím / Mực xanh` · `Chậm / Vừa / Từng bước` · `Tập nhớ (ẩn 5s)` · `Số cá 3/5/8` · `Nhịp 5p/8p/Tự do`.
  4. **Giọng đọc tiếng Việt 0 đồng (Web Speech API `vi-VN` trên điện thoại):** công tắc bật/tắt + chọn lối đánh vần `Sau 1956 (bờ-a-ba)` / `Trước 1956 (bê-a-ba)` + tự đọc lời khen khi bấm `+1 🐟`.
  5. **Sổ tiến độ:** chạm từng nét/chữ để đánh dấu `Chưa học` / `Đang tập` / `Hay viết ngược` / `Đã vững`.

### 5.2. Hợp đồng REST API (giới hạn body POST ≤ 3 072 B, ghi file qua `.tmp` + `rename`)
| Endpoint | Method | Payload / Mục đích |
|---|---|---|
| `/write` | `GET` | Trả trang HTML điều khiển Tập viết (`PROGMEM`) |
| `/api/write` | `GET` | Trả trạng thái hiện tại: `active`, `lessonId`, `text`, `stage`, `fish`, `goal`, `remainingMs`, `cfg` |
| `/api/write` | `POST` | `{"action":"start"\|"stop"\|"reward"\|"replay"\|"next"\|"step"\|"celebrate"\|"break"\|"reveal"}` |
| `/api/write/lesson` | `POST` | `{"id":"S07"}` hoặc `{"text":"má"}` |
| `/api/write/config` | `POST` | `{"slant":0\|15,"ink":"multi"\|"purple"\|"blue","speed":"slow"\|"med"\|"step","memory":false,"goal":5,"pomoMin":5,"breakMin":1}` |
| `/api/write/progress` | `GET` / `POST` | Đọc/lưu trạng thái tiến độ từng nét/chữ vào `/write_prog.json` |
| `/api/write/curriculum` | `GET` | Trả danh mục bài học 5 chặng (gửi theo từng `stage` `?stage=0..4` để không tốn heap tạo JSON lớn!) |

> **Lưu ý tiết kiệm RAM trên ESP8266:** Endpoint `/api/write/curriculum?stage=N` trả theo từng chặng nhỏ (< 2 KB/request) thay vì nhồi cả 120 bài vào một chuỗi JSON lớn làm tụt heap.

---

## 6. Cấu trúc thư mục dự án (Rust Workspace + ESP8266 PlatformIO)

```text
donghoesp8266/
├── Cargo.toml                         # Rust workspace root (host tools + no_std core)
├── crates/
│   ├── vnch-writing/                  # #![no_std] — Giáo trình VNCH, vector nét chữ, compose UTF-8, slant, tests
│   └── me-core/                       # #![no_std] — Decoder MEPK/MEC2 + Brain + Env + Sound (port Rust cho test & tương lai)
├── tools/
│   ├── asset-builder/                 # Rust CLI — sinh src/write/VnchData.h + (tùy chọn) thay thế tools/pet/*.py
│   └── desktop-sim/                   # Rust — Cửa sổ giả lập 240×320 + Web /write trên localhost:8080 + xuất PNG kiểm duyệt
├── platformio.ini                     # Giữ nguyên cấu hình ESP8266 hiện tại (4m3m, 160 MHz, SPI 10 MHz)
├── src/
│   ├── main.cpp                       # Thêm SCREEN_WRITE + định tuyến /write & /api/write/*
│   ├── me/                            # Giữ nguyên Mè (chỉ thêm 1-2 âm khen ngắn trong MeSound nếu cần)
│   └── write/                         # Module Tập viết mỏng cho ESP8266
│       ├── VnchData.h                 # SINH TỰ ĐỘNG bởi Rust tools/asset-builder
│       ├── WriteEngine.h/.cpp         # Vẽ ô ly + nét động incremental + Pomodoro + kết nối Mè
│       └── WriteWeb.h                 # Trang /write (PROGMEM) + Web Speech API vi-VN
└── docs/
    ├── tap_viet_vnch_rust_spec.md
    └── rust_migration_plan.md
```

---

## 7. Quy tắc bắt buộc cho Coding Agent

1. **Không sửa dây nối, không đổi `platformio.ini` (giữ nguyên `eagle.flash.4m3m.ld`, `SPI_FREQUENCY=10000000`, `f_cpu=160000000L`).**
2. **Không làm hỏng các tính năng đang chạy:** Mè, quạt, báo thức, đồng hồ, NTP, Open-Meteo, DHT21, Web `/` và `/me` phải giữ nguyên 100% hành vi.
3. **Không sửa tay `src/write/VnchData.h`:** mọi chỉnh sửa nét chữ hay bài học VNCH phải thực hiện trong `crates/vnch-writing` (Rust), chạy `cargo test` qua hết rồi mới chạy `cargo run -p asset-builder` để tái sinh `VnchData.h`.
4. **Kiểm chứng hình học bằng unit test Rust trước khi nạp ESP8266:**
   - 100% tọa độ nằm trong `y ∈ [-96, 160]`.
   - 100% chữ cong kín (`S07, o, ô, ơ, a, ă, â, d, đ, q, g`) có chiều vẽ **ngược chiều kim đồng hồ** (signed area > 0).
   - 100% tổ hợp nguyên âm có dấu tiếng Việt phân rã & đặt dấu chính xác, 0 panic.
5. **Tuân thủ nghiêm ngặt checklist tài nguyên ESP8266:** đo trước/sau qua lệnh `sys` (`Flash`, `RAM tĩnh`, `Free heap`, `Max block`, `Cont stack`, `loop() max ms`) và ghi nhận kết quả.
