# Checklist kiểm tra và tối ưu tài nguyên – ESP8266 NodeMCU v2 / Mè

## Mục tiêu

Tối ưu **Flash, RAM, CPU và điện năng** trên ESP8266 mà không làm mất các chức năng đang chạy: TFT ST7789, thú nuôi Mè, DHT21, Wi-Fi, NTP, Open-Meteo, web server, báo thức và lưu LittleFS.

> Nguyên tắc bắt buộc: **đo trước – thay đổi một nhóm – đo lại – chỉ giữ thay đổi có lợi ích thực tế**. Không đổi sang Assembly, raw HEX hay ngôn ngữ khác chỉ vì giả định rằng chúng tự động nhẹ hoặc tiết kiệm pin hơn.

### Cách đọc trạng thái (lần chạy 2026-11-29)

- `[x]` đã làm/đã đo trên thiết bị thật, kết quả ghi ngay sau mục.
- `[ ]` **chưa làm**, có ghi lý do (thường là: cần đồng hồ đo dòng, cần thao tác phần cứng, hoặc cần soak dài hơn).
- **N/A** – không áp dụng cho thiết kế hiện tại (giải thích kèm).

Công cụ đo đã có sẵn trong firmware:

- Gõ `sys` qua Serial (115200) để in: uptime, heap/min heap, largest block, fragmentation, cont stack còn trống, loop() dài nhất + số loop > 50 ms, CPU MHz, RSSI, trạng thái NTP, LittleFS used/total, sketch size/free. Firmware tự in dòng này mỗi 10 phút (`[sys] periodic`).
- Mỗi lần boot in `[sys] boot, reset: <lý do reset>, core, sdk`.
- `me stat` in thống kê của Mè; mỗi clip in thời lượng thực/kế hoạch và thời gian vẽ frame; `[me] show` in thời gian vẽ lại toàn màn hình Mè.
- `tools/pet/test/run_tests.py`: kiểm thử host (decoder so khớp từng bit, mô phỏng brain nhiều ngày) – chạy trước mỗi lần nạp.

---

## 0. Chốt cấu hình và tạo mốc chuẩn (Baseline)

- [x] Ghi lại board, SDK/core, compiler, thư viện TFT, SPI, CPU.
  NodeMCU v2 (ESP-12E, 4 MB flash) · core 3.1.2, NONOS SDK 2.2.2-dev(38a443e) · xtensa-lx106 gcc (PlatformIO) · TFT_eSPI, ST7789 240×320, **SPI 10 MHz** (giữ theo lựa chọn ổn định của chủ dự án) · **CPU 160 MHz** (xem §3 vì sao không còn 80 MHz).
- [x] Phân vùng Flash: `eagle.flash.4m3m.ld` – sketch tối đa 1 019 KB, LittleFS 3 048 KB (0x2FA000), block 8 KB. Không dùng được OTA: OTA cần vùng trống ≥ kích thước firmware, hiện chỉ còn 496 KB trống < 525 KB firmware → nạp qua USB.
- [x] Build release, lưu binary + revision: `.pio/build/nodemcuv2/firmware.bin` 537 696 B. Chưa có commit git cho bản này (chủ dự án chưa yêu cầu commit) → xem §12 về cách quay lại.
- [x] Kích thước firmware & LittleFS: xem bảng.
- [x] Heap sau boot / sau Wi-Fi / sau web server / theo thời gian: xem bảng và §2.
- [x] Largest free block & fragmentation: có (`ESP.getMaxFreeBlockSize`, `ESP.getHeapFragmentation`).
- [x] Thời gian render: đo (xem bảng).
- [ ] **Dòng điện ở đầu pin – chưa đo.** Không có đồng hồ đo dòng nối vào mạch; không thể suy ra từ phần mềm. Cần USB tester (vd. loại UM25C/FNB58) hoặc multimeter nối tiếp ở đầu pin.
- [x] Điều kiện đo: đèn nền 100% (giờ ban ngày), Wi-Fi RSSI −60 dBm, CPU 160 MHz, cấp nguồn USB (ADC pin = 1024 → luôn báo 4.36 V/100% khi cắm USB).
- [ ] Chạy bản chuẩn **vài giờ**: mới 884 s (rút cáp, §9). Chưa chạy ≥ 24 h.

### Bảng baseline (đo trên thiết bị, 2026-11-29)

| Chỉ số | Giá trị | Ghi chú/điều kiện đo |
|---|---:|---|
| Firmware binary | 537 696 B (52% của 1 019 KB) | `.irom0.text` 492 KB, `.text1` (IRAM) 28.9 KB, `.rodata` 10.5 KB |
| RAM tĩnh (.data+.rodata+.bss) | 47 280 B / 81 920 B | `me` (MePet) 7.9 KB, trong đó từ điển deflate 4 KB |
| LittleFS đã dùng / tổng | 2 768 KB / 3 048 KB (còn 280 KB) | `me.pak` 2 737 KB + alarms/location |
| Free heap sau boot (trước Wi-Fi) | 32 160 B | sau khi nạp asset Mè |
| Free heap trước gọi thời tiết | 30 560 B (max block 30 232) | Wi-Fi + NTP đã chạy |
| Free heap khi chạy (web server + Mè) | 29 032 B (min 28 928) → **27 128 B** sau khi thêm web điều khiển + tiếng kêu | sau ~25 s; −1.9 KB (bảng chuỗi nằm trong RAM) |
| Free heap sau 10 phút | 29 048 B | min 23 392 B lúc test web; frag 3%; stack còn trống thấp nhất 1 440 B |
| Largest free block | 28 904 B | |
| Heap fragmentation | 1% | |
| Cont stack còn trống | 2 256 / 4 096 B | đỉnh dùng ~1.8 KB |
| Full-screen render (Mè: quạt + mèo) | 218–229 ms | 240×320, SPI 10 MHz |
| Frame Mè nhỏ (mắt, đuôi) | 4.6–6.3 ms trung bình | dirty-rect |
| Frame Mè lớn (đổi tư thế) | 92 ms trung bình, max 102 ms | gần giới hạn SPI 10 MHz |
| Đầu quạt (1 frame) | ~14.7 ms trung bình | |
| loop() dài nhất | 115 ms | do frame lớn; 26 lần >50 ms / 90 s |
| Boot → Mè hiện ra | 10.6 s | trước sửa NTP: ~60 s |
| Dòng điện (idle / Wi-Fi / animation / đỉnh) | **chưa đo** | cần đồng hồ đo dòng |

---

## 1. Flash và dung lượng firmware

- [x] Phân tích section/symbol (`xtensa-lx106-elf-size -A`, `nm --size-sort`). Lớn nhất trong flash: `index_html` 7.9 KB (trang web báo thức), `_strtod`/`_dtoa` (float JSON), lwIP TCP, `HTTP_STYLE` của WiFiManager, `spiffs_page_consistency_check` (SPIFFS bị kéo vào bởi `SMOOTH_FONT` của TFT_eSPI).
- [x] Sprite/frame trùng: asset Mè do `tools/pet/build_assets.py` sinh, đã khử trùng bằng vòng lặp (bản ghi loop trong định dạng MEC2) và dirty-rect giữa các frame; build tự kiểm tra (assert) ảnh mèo không đè vùng quạt.
- [x] Asset lớn nằm ở LittleFS (`/me.pak`), firmware chỉ chứa bảng offset (`MeAssets.h`).
- [x] Không nhúng bản sao sprite – mỗi blob chỉ có một offset trong pak.
- [x] Manifest asset: header pak (`MEPK` + version 16 ký tự + độ dài) và `src/me/MeAssets.h` (tên clip, offset, độ dài, thời lượng); firmware từ chối pak sai version.
- [x] Asset đọc theo từng phần: decoder đọc chunk 256 B, giải nén theo từng dòng.
- [x] So sánh tổng chi phí nén: raw RGB565 cho bộ clip hiện tại ≈ vài chục MB (không vừa flash 4 MB); định dạng chỉ số màu 8-bit + deflate (wbits 12) là bắt buộc, giá: 4 KB RAM từ điển + CPU giải nén (frame nhỏ ~5 ms, frame lớn bị giới hạn bởi SPI chứ không phải giải nén).
- [x] Giữ nén: có (lý do trên).
- [ ] Log debug: **giữ có chủ đích**. `DHT Debug`/`Battery` (~40 B mỗi 3 s ≈ 0.1% băng thông UART) và log `[me]`/`[sys]` là công cụ đo của checklist này; chi phí đo được không đáng kể. Có thể tắt sau khi soak 24–72 h xong.
- [x] Dự phòng phân vùng: sketch còn 496 KB (49%); LittleFS còn 280 KB.
- [ ] Tùy chọn **chưa làm** (lợi ích nhỏ, không cần thiết vì flash còn dư): bỏ `SMOOTH_FONT` nếu không dùng font smooth → bớt SPIFFS (~vài KB flash, 0 RAM).

**Không làm:** tự viết lại driver/thư viện lớn chỉ để giảm vài byte; nhét mọi dữ liệu vào raw HEX; chuyển asset sang firmware nếu điều đó làm firmware vượt phân vùng.

---

## 2. RAM và heap

- [x] Buffer tĩnh lớn nhất: `me` 7.9 KB (palette 512 B, dòng 480 B, từ điển 4 KB, bảng offset quạt…), `g_ic` 1.7 KB (SDK), `server`/`tft` ~0.3 KB.
- [x] Không framebuffer full-screen: đúng – vẽ theo rect/dòng.
- [x] Dirty-rect + buffer theo dòng: đúng.
- [x] Không đọc toàn asset vào RAM: đúng.
- [x] Không malloc/free trong đường animation: decoder dùng buffer tĩnh trong `MePet`; heap đứng yên trong khi clip chạy (29 032 B suốt nhiều clip).
- [x] `String`/HTTP/JSON: thời tiết dùng `getString()` (~1 KB payload) + filter JSON → chỉ giữ trường cần dùng. Chấp nhận vì max block 30 KB ≫ payload; chuyển sang stream có rủi ro với chunked encoding.
- [x] Giới hạn kích thước request: **đã thêm** – body POST `/api/alarms`, `/api/location` > 3 072 B → 400 (`MAX_POST_BODY`). Kiểm thử: POST 4 KB → 400; JSON hỏng → 400.
- [x] Không có mảng lớn trên stack; cont stack đỉnh ~1.8/4 KB.
- [x] ArduinoJson v7 cấp phát động nhưng ngắn hạn (trong handler) và đã giới hạn đầu vào.
- [x] Giải phóng response: `payload`/`doc` là biến cục bộ, hết hàm là giải phóng.
- [x] Theo dõi heap theo thời gian: có (`[sys]` mỗi 10 phút, `heapMin`).
- [ ] Soak **24 giờ: chưa**. Mới 884 s (§9).
- [ ] Đường lỗi: đã kiểm **JSON hỏng / body quá lớn** (400, heap không đổi) và **NTP mất gói**. **Chưa** kiểm: mất Wi-Fi giữa chừng, LittleFS hỏng, DHT rút dây – cần thao tác tay (§9).

**Đạt khi:** heap ổn định theo thời gian, không có cấp phát lớn bất ngờ, không cần framebuffer lớn và các luồng lỗi không làm rò RAM.

---

## 3. CPU và thuật toán

- [x] Đo thời gian: renderer (bảng §0), DHT21 – không đo riêng; theo giao thức ~5–6 ms/lần (DERIVED) mỗi 3 s ≈ 0.2% CPU. loop() rảnh: ~19 000 vòng/s (1.71 triệu vòng/90 s) → CPU chủ yếu chờ.
- [x] Hotspot thực: frame lớn của Mè (92 ms) – bị chặn bởi SPI 10 MHz (240×~150 px × 16 bit ≈ 58 ms riêng truyền bus) chứ không phải thuật toán.
- [x] State machine theo `millis()`: Mè, quạt, còi, nút đều không chặn. **Còn chặn (có chủ đích, đã đo):** gọi thời tiết ~0.4 s (30 phút/lần, không chạy giữa clip), NTP ≤ 1 s khi mất gói (1 giờ/lần khi đã có giờ, 15 s/lần khi chưa, không chạy giữa clip), `delay()` chỉ ở setup / reset Wi-Fi / portal.
- [x] Lịch sinh hoạt chỉ tính khi chọn hành động mới (`MeBrain::next`), không mỗi vòng.
- [x] Animation dùng frame dựng sẵn (không sin/cos lúc chạy).
- [x] Số thực: chỉ ở heat index (mỗi 3 s) và đo pin – không ở đường render.
- [x] Random chỉ khi kết thúc clip/khoảng nghỉ.
- [ ] So sánh `-Os` vs `-O2`: **chưa** – không cần (hotspot là SPI).
- [ ] LTO: **chưa/không làm** – core ESP8266 + thư viện chưa kiểm chứng LTO; lợi ích không có hotspot CPU tương ứng.
- [x] 80 → 160 MHz: **đã có benchmark chứng minh**: frame lớn 138 ms (80 MHz) → 93 ms (160 MHz), cần để clip chạy đúng nhịp. [ ] Chưa đo dòng/nhiệt ở hai mức (cần đồng hồ đo dòng).

### Quy tắc Assembly / ngôn ngữ khác

- [x] Không chuyển sang Assembly/ngôn ngữ khác. Hotspot duy nhất là truyền SPI – Assembly không vượt được giới hạn bus. Nếu cần nhanh hơn: thử SPI 20 MHz (cần xác nhận bằng mắt không lỗi hình) – **chưa làm** vì SPI 10 MHz là lựa chọn ổn định của chủ dự án.
- N/A các mục còn lại (không có thử nghiệm Assembly).

---

## 4. TFT, sprite và animation

- [x] Không framebuffer full-screen.
- [x] Chỉ vẽ vùng thay đổi (rect từ diff giữa các frame, tối đa 48 rect/frame).
- [x] Không gửi lại vùng không đổi (diff khi build asset).
- [x] Một cửa sổ SPI cho mỗi rect, `startWrite` một lần mỗi rect.
- [x] Đọc LittleFS theo chunk 256 B.
- [x] Pixel nền: rect chỉ bao vùng đổi; nền tĩnh vẽ một lần khi `show`.
- [x] Bộ phận dùng chung: frame lặp dùng bản ghi loop (không lưu lại).
- [x] Khi ngủ/ngồi yên: khoảng nghỉ 15–60 s khi ngủ, không vẽ gì trong khoảng nghỉ (chỉ quạt quay nếu đang bật).
- [x] Đối chiếu SPI: 10 MHz → 240×320 full ≈ 123 ms lý thuyết; đo 218–229 ms cho full redraw (gồm giải nén + nhiều rect).
- [ ] **Không nhấp nháy/không sót pixel: chưa xác nhận bằng mắt** – tôi không nhìn thấy màn hình. Host test xác nhận ảnh giải mã trùng từng bit với ảnh nguồn (829 màn hình) nhưng không thay thế được việc nhìn thật.

**Backlight:** đã điều khiển bằng PWM qua **D6/GPIO12** (100% 06–18h, 50% 18–22h, 10% 22–06h; màn đồng hồ/báo thức luôn 100%) – **với điều kiện chân BLK đã được nối lại sang D6**. Nếu BLK vẫn nối cố định 3V3 thì PWM không có tác dụng.

---

## 5. Wi-Fi, NTP, Open-Meteo và web server

- [x] Không reconnect dồn dập: dùng auto-reconnect của SDK; loop chỉ kiểm trạng thái 2 s/lần.
- [x] Cache thời tiết đã parse (biến toàn cục), không giữ payload.
- [x] Chu kỳ 30 phút; timeout HTTP 10 s; lỗi → thử lại sau 30 phút (backoff cố định).
- [x] NTP: **sửa lỗi** – trước đây `pool.ntp.org` chỉ trả lời 2/5 gói trên mạng này, setup chờ ~54 s rồi vẫn in "OK" dù chưa có giờ, và `update()` chặn 1 s mỗi giây khi mất gói. Nay: xoay vòng `time.google.com → asia.pool.ntp.org → time.cloudflare.com → pool.ntp.org`, setup thử tối đa 8 lần, sau đó 1 giờ/lần (15 s/lần khi chưa có giờ), không chạy giữa clip. Đo: đồng bộ ở giây 9.4 sau boot (lần thử thứ 2), boot → Mè 10.6 s.
- [x] Chỉ giữ trường cần dùng (filter JSON).
- [ ] Giới hạn HTTP response thời tiết: **chưa** giới hạn cứng; payload thực ~1 KB, max block 30 KB. Rủi ro thấp.
- [x] Không polling web từ firmware.
- [ ] Modem sleep / light sleep: **chưa đo** (cần đồng hồ đo dòng). Mặc định SDK đã là modem sleep.
- [x] Không Deep Sleep (đúng yêu cầu).
- [ ] Đo dòng chế độ chờ: chưa (cần thiết bị).
- [x] **HTTPS → HTTP cho Open-Meteo**: BearSSL cần ~25 KB heap, chỉ còn ~30 KB → crash Exception 29 trong SDK Wi-Fi (đã quan sát). Đánh đổi: dữ liệu thời tiết công khai, không có bí mật; rủi ro là bị sửa dữ liệu trên đường truyền (chỉ ảnh hưởng hiển thị thời tiết).
- [x] Web server chạy khi Mè animation: GET `/` 65–410 ms, `/api/alarms` 37 ms (đo từ PC trong khi clip chạy).

---

## 6. Cảm biến, buzzer và lịch Mè

- [ ] DHT21 đọc **3 s/lần (giữ nguyên)**, không đổi sang 30–60 s: chi phí ~0.2% CPU (DERIVED), và bộ điều khiển quạt (EMA α=0.2, dwell 60 s) được chỉnh theo nhịp 3 s. Đổi nhịp phải chỉnh lại α.
- [x] Lỗi cảm biến: NaN → dùng nhiệt độ/độ ẩm thời tiết; dữ liệu cũ > 10 phút → quạt tắt.
- [x] Hysteresis: ngưỡng heat index 29/33/38 °C, trễ 1 °C, EMA, tối thiểu 60 s giữa hai lần đổi tốc độ. Mô phỏng 7 ngày: không dao động.
- [x] Lịch Mè theo sự kiện (pha ngày, có jitter ±15 phút).
- [x] Random khi chọn hành động mới.
- [x] Khi ngủ: khoảng nghỉ dài, không render; cảm biến vẫn đọc (cần cho quạt).
- [x] Buzzer non-blocking (nhịp theo `millis()`), riêng beep reset Wi-Fi 1 s (có chủ đích).

---

## 7. LittleFS và độ bền lưu trữ

- [x] Không ghi trong vòng lặp: chỉ ghi khi POST từ web.
- [x] Gom thay đổi: một lần ghi mỗi POST.
- [x] Không ghi định kỳ.
- [x] **Ghi an toàn – đã thêm**: ghi `/alarms.tmp` / `/location.tmp` rồi `rename` (lfs_rename thay thế nguyên tử). Kiểm thử: POST lại đúng danh sách báo thức → đọc lại trùng khớp từng byte, log "Alarms saved".
- [x] Kiểm kết quả ghi: kiểm số byte và `rename`; lỗi → log "Failed to write…".
- [x] Mặc định khi file hỏng/thiếu: `| "00:00"`, `| 10.82`… (có sẵn); thiếu `me.pak`/sai version → chạy như đồng hồ thường.
- [x] Không lưu trạng thái animation.
- [x] Dung lượng: còn 280 KB trống.

---

## 8. Pin và đo điện năng

- [ ] Đo dòng tại nguồn – **chưa** (cần thiết bị đo). Toàn bộ mục 8 chờ phép đo.
- [ ] Tách dòng từng khối – chưa.
- [ ] Đo theo trạng thái – chưa.
- [x] Backlight PWM: phần mềm đã làm (D6/GPIO12, 1 kHz, 8-bit) – **phụ thuộc việc nối lại BLK** (§4).
- [x] **Giảm đèn nền theo trạng thái Mè (đợt 2)**: khi Mè ngủ (cuộn tròn) đèn nền giảm còn 20% (mặc định), tùy chọn tắt hẳn khi Mè ngủ đêm, nút "Tắt màn" trên web (nhấn nút để bật lại). Đo trên thiết bị: giờ ngủ trưa → `bl 20`; "Tắt màn" → `bl 0`. Mức tiết kiệm mA **chưa đo** (cần đồng hồ). Lưu ý: màu nền sáng/tối **không** đổi đáng kể dòng tiêu thụ của LCD – chỉ đèn nền mới có tác dụng.
- [ ] So sánh 80/160 MHz bằng dòng – chưa (đã có số đo hiệu năng, §3).
- [ ] Wi-Fi power-save – chưa đo.
- [ ] Ước tính thời lượng pin – chưa (cần dòng trung bình đo được).
- [ ] ADC pin: khi cắm USB ADC bão hòa (1024 → 4.36 V); mạch chia áp tiêu hao bao nhiêu – chưa đo.
- [x] Không Deep Sleep (đúng yêu cầu).

---

## 9. Kiểm thử hồi quy sau mỗi đợt tối ưu

- [x] Boot: đã boot nhiều lần qua RTS; reset reason được in. [ ] **Boot nguội (rút nguồn cắm lại)** còn lỗi `boot mode:(2,7)` khi D4 (DHT) bị kéo thấp lúc cấp nguồn → cần **điện trở 10 kΩ kéo D4 lên 3V3** (phần cứng).
- [x] Mè chạy liên tục, không kẹt state (884 s trên thiết bị + mô phỏng host 7 ngày).
- [ ] Chuyển ngày/đêm: đã mô phỏng trên host (7 ngày); chưa quan sát thật qua 22:00/06:00.
- [x] DHT21 mất kết nối: đã xảy ra thật sau khi cắm lại USB (mọi lần đọc trả NaN) → quạt chuyển sang dữ liệu thời tiết (HI 33.5 → số 2), Mè chạy bình thường, heap 29 032 B, không treo.
- [ ] Wi-Fi mất rồi có lại: chưa (cần tắt router/AP).
- [x] Web server khi Mè animation: OK (§5).
- [x] Báo thức chiếm màn hình, `stop_alarm` trả về Mè: đã kiểm (phiên trước).
- [x] Nút: nhấn ngắn → đồng hồ, tự về Mè sau 20 s (đo: 120.3 s → 140.6 s).
- [x] LittleFS đọc asset + ghi báo thức ổn định.
- [ ] Soak 24 h: **chưa** – soak 1 giờ dừng ở 884 s vì chủ dự án rút cáp USB (không phải lỗi firmware/nguồn). Đến lúc đó: không exception/watchdog, heap ổn định. Khuyến nghị: để máy chạy, sau 24 h gõ `sys` hoặc đọc dòng `[sys] periodic`.
- [x] Trong 884 s: không watchdog/crash, heap không giảm dần (29 032 → 29 048 B).

---

## 10. Báo cáo của đợt này

"Trước" = bản Mè trước đợt audit (cùng ngày); "Sau" = bản đã nạp.

| Chỉ số | Trước | Sau | Chênh lệch | Điều kiện đo |
|---|---:|---:|---:|---|
| Flash dùng (firmware) | 532 415 B | 533 551 B | +1.1 KB | thêm đo đạc `sys`, xoay NTP, ghi an toàn; file .bin 537 696 B |
| LittleFS đã dùng | 2 768 KB | 2 768 KB | 0 | |
| Free heap khi chạy | 29 520 B | 29 032 B | −488 B | sau 90 s; chênh do timing/khối Wi-Fi, không phải biến tĩnh mới (+328 B .bss) |
| Free heap sau 10 phút | – | 29 048 B (min 23 392 khi test web) | | soak dừng ở 884 s, xem dưới |
| Largest free block | – | 28 904 B | | |
| Heap fragmentation | – | 1% | | |
| Boot → Mè | ~60 s | 10.6 s | −49 s | NTP xoay vòng server |
| NTP đồng bộ | không bao giờ | lần thử thứ 2, ở giây 9.4 sau boot | | time.google.com mất 1 gói, asia.pool.ntp.org trả lời 158 ms |
| Thời lượng clip thực/kế hoạch | 5–10× (NTP chặn) | 1.00–1.02× (frame nhỏ), 1.17× (frame lớn) | | |
| Full-screen render | – | 218–229 ms | | SPI 10 MHz |
| Dòng điện | chưa đo | chưa đo | | cần thiết bị |
| Thời gian soak test | 4 phút | 884 s (dự kiến 1 giờ) | | dừng do rút cáp USB lúc 12:24:07 |
| Reset/crash trong test | 0 | 0 | | |

Thay đổi trong đợt này (file `src/main.cpp`, `src/me/MePet.cpp`):

1. **NTP xoay vòng server + giới hạn thời gian chờ lúc boot** – vấn đề: không bao giờ có giờ thật, boot chậm 54 s, setup báo "OK" sai. Đo trước/sau ở bảng.
2. **Ghi file cấu hình qua tmp + rename** – vấn đề: mất điện giữa lúc ghi làm hỏng `alarms.json`. Rủi ro: không đổi định dạng file.
3. **Giới hạn body POST 3 KB** – vấn đề: body lớn có thể làm cạn heap ~29 KB. Kiểm thử 400.
4. **So sánh `millis()` an toàn khi tràn số** (beep xác nhận, tự tắt báo thức) – vấn đề: sau 49.7 ngày `now > timeout` sai.
5. **`snprintf` cho chuỗi ngày** – bỏ cảnh báo overflow (không xảy ra với ngày hợp lệ).
6. **Đo đạc**: lệnh `sys`, `[sys] periodic` mỗi 10 phút, lý do reset lúc boot, thời gian full redraw.

### Quy tắc chấp nhận thay đổi

- [x] Có số đo trước/sau (bảng trên).
- [x] Không mất tính năng (nút, báo thức, web, Mè, thời tiết đều kiểm lại).
- [x] Heap không kém ổn định (xem soak).
- [x] Không tăng độ trễ hiển thị/web.
- N/A Assembly.
- [x] Cách build/quay lại: §12.

---

## 11. Bổ sung so với checklist gốc (các mục còn thiếu)

Những điểm checklist gốc chưa có, đã phát hiện khi làm trên thiết bị thật:

- [x] **Lời gọi mạng chặn vòng lặp**: liệt kê và giới hạn mọi lời gọi chặn (NTP ≤ 1 s, HTTP ≤ 10 s); không chạy giữa animation. (Đây là nguyên nhân clip dài gấp 5–10 lần.)
- [x] **Khả năng truy cập server thực tế trên mạng triển khai**: đo tỉ lệ trả lời (NTP pool 2/5). Không giả định server mặc định hoạt động.
- [x] **Không in "OK" khi thao tác thất bại**: log phải phản ánh kết quả thật (setup NTP cũ).
- [x] **TLS và heap**: BearSSL cần ~25 KB; ghi lại quyết định HTTP/HTTPS và đánh đổi.
- [x] **Stack (cont 4 KB)**: theo dõi `ESP.getFreeContStack()` – hiện còn 2 256 B.
- [x] **Lý do reset** in lúc boot để phân biệt watchdog/exception/brownout trong soak dài.
- [x] **Độ trễ loop() tối đa** (ảnh hưởng nút, web, báo thức): 115 ms.
- [x] **Tràn `millis()` sau 49.7 ngày**: mọi so sánh thời gian dùng phép trừ.
- [x] **Giới hạn đầu vào web** (body POST).
- [x] **Khớp version asset ↔ firmware**: pak có version, firmware từ chối pak lệch; luôn `uploadfs` trước `upload` khi asset đổi.
- [x] **Chân strapping khi boot**: GPIO0 (nút), GPIO2/D4 (DHT, cần pull-up 10 kΩ), GPIO15/D8 (còi – phải ở mức thấp khi boot; TFT CS đã được dời sang D0 vì lý do này) – ảnh hưởng boot nguội.
- [ ] **Tự nóng của cảm biến**: DHT21 đọc 35.7–36.5 °C trong phòng. Cần so với một nhiệt kế độc lập; nếu DHT đặt sát ESP/ổn áp/đèn nền, nhiệt độ đọc cao hơn thật → quạt của Mè bật quá mạnh. **Cần chủ dự án kiểm.**
- [ ] **Brownout khi Wi-Fi phát + đèn nền + còi** trên pin: cần đo dòng đỉnh/điện áp (chưa có thiết bị).
- [x] **Kiểm thử host tự động** (decoder, brain) trước mỗi lần nạp.
- [ ] **Bảo mật web nội bộ**: web báo thức không có mật khẩu – ai trong cùng Wi-Fi cũng đổi được báo thức. Chấp nhận cho mạng gia đình; ghi nhận, chưa làm.
- [ ] **OTA**: không khả dụng – vùng trống 496 KB < firmware 525 KB. Nạp qua USB.

---

## 11b. Đợt 2 – điều khiển qua web, tiếng kêu, tiết kiệm đèn nền (2026-11-29)

| Hạng mục | Kết quả đo trên thiết bị |
|---|---|
| Trang `/me` | 8.6 KB, tải 0.15 s |
| `POST /api/me` (hành động/quạt/âm thanh/cài đặt) | 19–200 ms, đổi màn hình ~0.29 s (vẽ lại toàn màn) |
| Hành động → Mè đi tới tư thế rồi diễn | đúng: vd "ru ngủ" SIT → sit_to_loaf → loaf_to_curl → curl_breathe |
| Đầu vào sai | `act` lạ / clip lạ → 400; body > 3 KB → 400; đang báo thức → 409 |
| Heap rảnh | 27 128 B (min 24 872 khi xử lý request), frag 2% |
| Cont stack còn trống (thấp nhất) | 1 952 B |
| Tiếng kêu + PWM đèn nền cùng lúc | không crash; **âm thanh chưa được nghe kiểm** (tôi không nghe được) |
| Kiểm thử host | thêm: đường đi giữa mọi cặp tư thế ≤ 3 bước, giữ tư thế thắng lịch ngủ, 9 âm thanh đúng tần số/thời lượng |

- [ ] Loại còi (chủ động/thụ động) chưa xác định: với còi **chủ động** (có mạch dao động sẵn) tiếng meo nghe như tiếng rè đổi nhịp; với còi **thụ động** nghe ra cao độ trượt. Cần chủ dự án nghe thử (`me snd meow` hoặc nút trên web).

## 12. Build, nạp và quay lại

```bash
python3 tools/pet/test/run_tests.py                       # kiểm thử host
python3 tools/pet/build_assets.py                         # chỉ khi đổi asset Mè
sg dialout -c "pio run -e nodemcuv2 -t uploadfs"          # chỉ khi me.pak đổi (≈4 phút)
sg dialout -c "pio run -e nodemcuv2 -t upload"            # firmware
```

Quay lại bản trước: bản gốc trước Mè nằm ở commit `0bc2abf` (`git stash` / `git checkout 0bc2abf -- src/main.cpp platformio.ini` rồi nạp; lưu ý bản gốc dùng BLK cố định và không cần `me.pak`). Bản hiện tại **chưa được commit** – nên commit trước khi sửa tiếp.

## Thứ tự ưu tiên còn lại

1. **Phần cứng (chủ dự án):** pull-up 10 kΩ D4→3V3; xác nhận BLK đã nối D6; cắm thẳng USB không qua hub; kiểm nhiệt độ DHT với nhiệt kế khác.
2. **Đo dòng điện** (§0, §5, §8) bằng USB tester/multimeter.
3. **Soak 24–72 h**, đọc `[sys] periodic`.
4. **Kiểm lỗi thật**: rút DHT, tắt Wi-Fi, qua 22:00/06:00.
5. Tùy chọn: SPI 20 MHz (cần nhìn màn hình xác nhận), bỏ `SMOOTH_FONT`.
