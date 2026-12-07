# Kế Hoạch Triển Khai Trên Phần Cứng ESP8266 Hiện Có (Lõi & Công Cụ Rust + Runtime Mỏng ESP8266)

**Đặc tả gốc bắt buộc đọc trước:** [tap_viet_vnch_rust_spec.md](tap_viet_vnch_rust_spec.md)  
**Tài liệu nền của mạch hiện tại:** [README.md](../README.md) · [me_esp8266_resource_audit_checklist.md](me_esp8266_resource_audit_checklist.md) · `src/main.cpp` · `src/me/`

---

## Tổng quan lộ trình (6 Mốc: M0 → M5)

Toàn bộ phần khó nhất (**giáo trình VNCH trước 1975, dữ liệu nét chữ vector, kiểm chứng hình học chống viết ngược, phân rã tiếng Việt có dấu, giả lập 240×320 + Web UI**) được xây dựng và kiểm thử **100% bằng Rust trên PC** ở `M0–M2`, sau đó sinh bảng `PROGMEM` sang ESP8266 ở `M3–M5` mà **không cần `uploadfs` lại `me.pak`** và **không cần đổi mạch phần cứng**:

```text
M0: Dựng Cargo Workspace (crates/vnch-writing, tools/asset-builder, tools/desktop-sim)
 │
 ▼
M1: Lõi Giáo trình VNCH trước 1975 trong Rust (crates/vnch-writing) + Unit Test hình học & tiếng Việt
 │
 ▼
M2: Trình giả lập 240×320 & Web /write trên PC (tools/desktop-sim)
 │    └──► [CỔNG DUYỆT BẰNG MẮT: Xuất PNG toàn bộ nét/chữ đứng 0° & nghiêng 15° + test /write]
 │
 ▼
M3: Codegen Rust -> src/write/VnchData.h (PROGMEM) + Port tools/pet sang Rust (tùy chọn)
 │
 ▼
M4: Firmware mỏng ESP8266 (src/write/WriteEngine + WriteWeb + gắn vào src/main.cpp)
 │    └──► Kiểm chứng pio run (Flash <= 600 KB, RAM tĩnh <= 49.5 KB)
 │
 ▼
M5: Nạp lên mạch ESP8266 thật, kiểm tra Serial `sys` & Soak Test + Thử cùng bé 5 tuổi
```

---

## Chi tiết từng Mốc & Tiêu chí hoàn thành (DoD)

### M0 — Khởi tạo Cargo Workspace song song với PlatformIO
**Mục tiêu:** Thêm cấu trúc Rust vào repo hiện có mà không làm ảnh hưởng lệnh `pio run`.

**Công việc:**
1. Tạo `Cargo.toml` workspace root gồm:
   - `crates/vnch-writing` (`#![no_std]`, `#![deny(clippy::unwrap_used)]`)
   - `crates/me-core` (`#![no_std]`, tùy chọn/song song để test bit-exact `data/me.pak` bằng Rust)
   - `tools/asset-builder` (Rust `std` CLI)
   - `tools/desktop-sim` (Rust `std` simulator 240×320)
2. Thêm `/target` vào `.gitignore` (nếu chưa có).
3. Xác nhận `pio run` vẫn build xanh bản firmware hiện tại 100%.

**Lệnh kiểm chứng (Gate M0):**
```bash
cargo check --workspace
cargo clippy --workspace --all-targets
pio run
```
**DoD:** Cả Rust workspace và PlatformIO ESP8266 đều build sạch, 0 lỗi.

---

### M1 — Lõi Giáo trình VNCH trước 1975 (`crates/vnch-writing`)
**Mục tiêu:** Hoàn thiện toàn bộ dữ liệu vector & logic sư phạm bằng Rust `no_std`, kiểm chứng chặt bằng unit test tự động.

**Công việc:**
1. **`glyphs.rs`:** Định nghĩa tọa độ vector chuẩn ô ly (`1 ô ly = 32`, `y = 0` là đường kẻ 1):
   - **13 nét cơ bản** (`S01`–`S13`, Lớp Đồng Ấu).
   - **10 chữ số `0–9`** (cao 2 ô ly).
   - **29 chữ cái thường tiếng Việt** (đúng chiều chuẩn, đúng độ cao 2 / 3 / 4 / 5 ô ly và phần dưới -2 / -3 ô ly).
   - **5 dấu thanh** (`sắc, huyền, hỏi, ngã, nặng`) và **dấu phụ chữ cái** (`^`, móc `ơ/ư`, trăng `ă`, gạch `đ`, chấm `i`).
2. **`curriculum.rs`:** Khai báo đủ 5 chặng bài học (Nét cơ bản, Nguyên âm & Dấu, Số `0–9`, Phụ âm đơn & Tiếng Nam Bộ *Em Học Vần*, 11 Phụ âm ghép & Từ/cụm ngắn) kèm `hint`, `spell_post56`, `spell_pre56`.
3. **`compose.rs`:** Phân rã chuỗi UTF-8 tiếng Việt (vd `ba`, `má`, `Mè`, `quà`, `nghỉ`, tên bé) thành danh sách glyph + gắn dấu thanh đúng nguyên âm chính.
4. **`slant.rs` & `animator.rs`:** Phép nghiêng `15°` bằng toán số nguyên (`x + (y * 27) / 100`) và nội suy đường cong Bézier bậc 2 tốc độ đều.
5. **`session.rs`:** State machine thanh cá 🐟 (`goal = 3..8`), đồng hồ Micro-Pomodoro (`5 phút / 1 phút nghỉ`), chế độ Tập nhớ (`5000 ms`).

**Lệnh kiểm chứng (Gate M1):**
```bash
cargo test -p vnch-writing
```
**DoD:**
- Unit test xác nhận **100% điểm tọa độ** nằm trong `y ∈ [-96, 160]`.
- Unit test xác nhận **toàn bộ nét cong kín** (`S07, o, ô, ơ, a, ă, â, d, đ, q, g`) có chiều vẽ **ngược chiều kim đồng hồ** (signed area > 0).
- Unit test xác nhận phân rã đúng **134 tổ hợp nguyên âm có dấu tiếng Việt** và toàn bộ danh sách từ *Em Học Vần*, không panic.

---

### M2 — Trình giả lập 240×320 & Web `/write` trên PC (`tools/desktop-sim`)
**Mục tiêu:** Cho phép chủ dự án **nhìn tận mắt từng nét chữ trên ô ly giấy ngà** và **bấm thử giao diện điện thoại `/write`** trước khi nạp xuống ESP8266.

**Công việc:**
1. Hiện thực `tools/desktop-sim` dùng `embedded-graphics-simulator` (cửa sổ 240×320, phóng 2×):
   - Vẽ đúng bảng màu vở xưa (giấy ngà `#FDF8EC`, lưới 4 ô ly xanh nhạt, đường kẻ nền đậm, ghost chữ, nét chạy chậm kèm chấm đặt bút đỏ, thanh cá 🐟).
   - Phục vụ trang Web `/write` + API `/api/write/*` trên `0.0.0.0:8080` (dùng đúng mã HTML/JS sẽ nhúng vào `src/write/WriteWeb.h`).
2. Thêm cờ `--export-sheets <dir>` xuất các ảnh PNG kiểm duyệt:
   - `01_strokes.png`: 13 nét cơ bản có đánh dấu điểm đặt bút & mũi tên chiều vẽ.
   - `02_digits.png`: Số `0–9`.
   - `03_letters_upright.png`: 29 chữ thường đứng (`0°`) trên ô ly.
   - `04_letters_slanted.png`: 29 chữ thường nghiêng (`15°` kiểu miền Nam xưa).
   - `05_words_sample.png`: Các từ *Em Học Vần* (`ba`, `má`, `bà`, `bé`, `cá`, `nhà`, `Mè`, `nghỉ`).

**Lệnh kiểm chứng (Gate M2 — CỔNG DUYỆT BẰNG MẮT):**
```bash
cargo run -p desktop-sim -- --export-sheets /tmp/vnch_sheets
cargo run -p desktop-sim -- --port 8080
```
**DoD:**
- Chủ dự án duyệt ảnh PNG tại `/tmp/vnch_sheets`: nét chữ cân đối, đúng tỷ lệ ô ly, dấu thanh đẹp, dáng nghiêng 15° tự nhiên.
- Mở `http://localhost:8080/write` trên điện thoại/trình duyệt: đổi chữ, gõ từ tự do, bật giọng đọc `vi-VN` (cả 2 lối *Sau 1956* và *Trước 1956*) hoạt động trơn tru.

---

### M3 — Rust Codegen sinh `src/write/VnchData.h` (`tools/asset-builder`)
**Mục tiêu:** Tự động hóa pipeline từ Rust `crates/vnch-writing` → C++ `PROGMEM` trên ESP8266.

**Công việc:**
1. Viết lệnh `cargo run -p asset-builder -- emit-vnch --out src/write/VnchData.h`:
   - Đọc trực tiếp bảng `GLYPHS` và `LESSONS` từ `crates/vnch-writing`.
   - Xuất file C++ header gọn nhẹ đặt toàn bộ mảng vào `PROGMEM` (`static const ... PROGMEM`).
   - In thống kê dung lượng ước tính (bắt buộc tổng bảng `VnchData.h` ≤ **14 KB Flash**, **0 B RAM**).
2. *(Khuyến khích, nếu gọn)* Thêm lệnh `verify-pak data/me.pak` trong `asset-builder` (dùng `crates/me-core`) để kiểm chứng gói Mè bằng Rust không cần Python.

**Lệnh kiểm chứng (Gate M3):**
```bash
cargo run -p asset-builder -- emit-vnch --out src/write/VnchData.h
cargo test --workspace
```
**DoD:** File `src/write/VnchData.h` được sinh sạch, có comment `DO NOT EDIT MANUALLY`, dung lượng Flash ước tính ≤ 14 KB.

---

### M4 — Tích hợp Firmware mỏng ESP8266 (`src/write/` + `src/main.cpp`)
**Mục tiêu:** Đưa chế độ Tập viết lên firmware PlatformIO ESP8266 hiện có mà vẫn nằm an toàn trong ngân sách RAM/Flash/SPI.

**Công việc:**
1. Tạo `src/write/WriteEngine.h/.cpp`:
   - Đọc dữ liệu từ `VnchData.h` bằng `pgm_read_byte` / `pgm_read_word`.
   - Bộ phân rã UTF-8 tiếng Việt gọn (khớp thuật toán đã test ở `crates/vnch-writing/src/compose.rs`, không dùng `String` động).
   - Vẽ giấy ngà, lưới 4 ô ly, ghost chữ 1 lần khi đổi bài; mỗi tick `30 ms` chỉ vẽ tăng dần đoạn nét mới (`≤ 15 ms` trên SPI 10 MHz).
   - State machine cá 🐟 + Pomodoro 5 phút / 1 phút + callback yêu cầu Mè ăn mừng (`me.act(...)`) hoặc nghỉ giải lao.
2. Tạo `src/write/WriteWeb.h`:
   - Nhúng trang HTML/CSS/JS `/write` trong `PROGMEM` (đồng bộ từ M2, có link qua lại `/` và `/me`).
3. Cập nhật tối thiểu `src/main.cpp` & `src/me/MeSound.h/.cpp`:
   - Thêm `SND_REWARD` (tiếng ting vui) vào `MeSound` (tùy chọn, hoặc dùng `SND_TRILL`).
   - Thêm `SCREEN_WRITE` vào `ScreenMode`.
   - Thêm nút D3 khi ở `SCREEN_WRITE` (1 bấm: `+1 🐟`, 2 bấm: bài tiếp, giữ 2 s: về Mè).
   - Thêm route `/write`, `/api/write`, `/api/write/lesson`, `/api/write/config`, `/api/write/progress`, `/api/write/curriculum` (theo `stage=0..4`, giới hạn body ≤ 3 072 B, ghi file `/write_cfg.json` & `/write_prog.json` qua `.tmp` + `rename`).
   - Cập nhật link nhỏ `✏️ Tập viết` trên trang `/me` (`src/me/MeWeb.h`) và trang `/`.

**Lệnh kiểm chứng (Gate M4):**
```bash
pio run
```
**DoD:**
- Biên dịch thành công không cảnh báo nghiêm trọng.
- Kiểm tra bảng bộ nhớ sau build của PlatformIO:
  - Flash firmware ≤ **600 KB / 1 019 KB** (còn dư ≥ 400 KB).
  - RAM tĩnh (`.data + .bss`) ≤ **49.5 KB / 81.9 KB** (tăng ≤ 2.2 KB so với baseline 47.3 KB).

---

### M5 — Nạp mạch ESP8266 thật, Đo đạc Checklist & Dùng thử cùng bé
**Mục tiêu:** Xác nhận thực tế trên mạch NodeMCU v2 đang có, đảm bảo 0 hồi quy cho Mè & Đồng hồ.

**Công việc:**
1. Nạp firmware mới qua USB (**không cần chạy `uploadfs`** vì không đụng `data/me.pak`!):
   ```bash
   pio run -t upload
   pio device monitor
   ```
2. Gõ lệnh Serial `sys` để đo và đối chiếu với [me_esp8266_resource_audit_checklist.md](me_esp8266_resource_audit_checklist.md):
   - Free heap sau boot & khi đang ở `SCREEN_WRITE` ≥ **24 KB** (min ≥ **20 KB** khi tải `/write` và `/api/write/curriculum`).
   - Heap fragmentation ≤ **5%**, cont stack còn trống ≥ **1 200 B**.
   - `loop()` khi vẽ nét không gây trễ Web Server hay giật tiếng còi.
3. Kiểm thử hồi quy:
   - Mè tự sinh hoạt, quạt tự đổi số theo DHT21, báo thức kêu và trả về đúng màn hình, 2 bấm D3 xem đồng hồ 20 s.
   - Mở `http://<IP>/write` trên điện thoại: chọn nét cơ bản → chọn chữ nghiêng 15° → gõ tên bé → bật giọng đọc `vi-VN` → bấm `+1 🐟` đủ 5 lần → Mè hiện ra ăn cá/nhảy mừng rồi tự quay về bài tiếp theo.
   - Thử gửi body > 3 KB và JSON hỏng vào `/api/write` → trả `400`, heap không rò.
   - Để mạch chạy liên tục (soak test) ≥ 12–24 giờ và kiểm lại dòng `[sys] periodic`.

---

## Prompt mẫu để giao cho Coding Agent khác

Bạn có thể copy đoạn sau giao trực tiếp cho coding agent triển khai:

```text
Hãy đọc kỹ 3 tài liệu sau trước khi viết code:
1. docs/tap_viet_vnch_rust_spec.md (đặc tả v2.2 — phần cứng ESP8266 hiện có + lõi/công cụ Rust)
2. docs/rust_migration_plan.md (kế hoạch triển khai M0 -> M5)
3. docs/me_esp8266_resource_audit_checklist.md (ràng buộc RAM/Flash/SPI/LittleFS trên ESP8266)

Yêu cầu triển khai:
- Làm trên đúng phần cứng ESP8266 NodeMCU v2 đang có trong repo (không đổi platformio.ini, không sửa dây nối, không đụng data/me.pak để tránh phải uploadfs lại).
- Xây dựng lõi giáo trình VNCH trước 1975, dữ liệu nét chữ vector, kiểm thử hình học, trình giả lập 240x320 và codegen `src/write/VnchData.h` bằng 100% Rust (Cargo Workspace).
- Thực hiện tuần tự từng mốc M0 -> M1 -> M2 -> M3 -> M4 -> M5. Không qua mốc sau khi Gate mốc trước chưa xanh.
- Tại M1, bắt buộc có unit test Rust kiểm tra: tọa độ nằm trong y in [-96, 160], chiều vẽ ngược chiều kim đồng hồ của nhóm chữ cong kín (S07, o, ô, ơ, a, ă, â, d, đ, q, g), và phân rã đúng 134 tổ hợp nguyên âm có dấu tiếng Việt.
- Dừng lại báo cáo kèm các ảnh PNG xuất từ `cargo run -p desktop-sim -- --export-sheets /tmp/vnch_sheets` sau khi xong M2 để tôi duyệt bằng mắt dáng chữ đứng (0°) / nghiêng (15°) và trang Web `/write` trước khi sinh `VnchData.h` và tích hợp vào firmware ESP8266 ở M3–M4.
- Ở M4, tuân thủ nghiêm ngân sách ESP8266: Flash <= 600 KB, RAM tĩnh <= 49.5 KB, 0 malloc trong vòng vẽ, giới hạn POST body <= 3072 B, ghi file JSON nguyên tử qua .tmp + rename.
```
