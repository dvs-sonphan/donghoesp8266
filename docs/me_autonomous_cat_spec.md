# MÈ — Đặc tả thú nuôi ảo tự sinh hoạt

**Phiên bản:** 1.0  
**Đối tượng:** Trẻ khoảng 5 tuổi  
**Phần cứng:** ESP8266 NodeMCU v2, TFT ST7789 240×320, DHT21, Wi-Fi/NTP, Open-Meteo, LittleFS.

## 1. Tầm nhìn

Mè là một chú mèo ảo tự sống. Mè tự thức dậy, ăn uống, chơi đùa, vệ sinh cơ thể, nghỉ ngơi và ngủ theo nhịp sinh hoạt hằng ngày. Trong mỗi khoảng thời gian, Mè chọn những hành động nhỏ một cách ngẫu nhiên nhưng có logic.

**Người dùng không điều khiển Mè.** Không có nhiệm vụ, thao tác chăm sóc bắt buộc, điểm số hay mục tiêu phải hoàn thành. Trẻ chỉ cần nhìn màn hình và bắt gặp Mè đang làm những việc khác nhau.

> Nguyên tắc cốt lõi: **Mè không chờ người chơi. Mè có cuộc sống riêng.**

### Mục tiêu trải nghiệm

- Mỗi lần trẻ nhìn vào màn hình, Mè có thể đang ở tư thế hoặc hành động khác.
- Mè có nhịp sống dễ hiểu: sáng thức dậy, ban ngày hoạt động xen kẽ nghỉ ngơi, chiều tối thư giãn, ban đêm ngủ.
- Mè có hành động nhỏ, đáng yêu, đôi khi bất ngờ, giống một con mèo thật.
- Mè phản ứng nhẹ nhàng với thời gian, nhiệt độ/độ ẩm phòng và thời tiết ngoài trời.
- Trải nghiệm thư giãn, không gây áp lực. Mè không chết, không bị phạt và không buồn bã vì trẻ không tương tác.

### Không làm

- Không điều khiển Mè bằng nút vật lý hoặc web.
- Không có tương tác cảm ứng.
- Không menu, nút ảo, thanh chỉ số, phần trăm, nhiệm vụ, thông báo chữ hoặc hướng dẫn chữ.
- Không hiển thị đồng hồ thường trực trên màn hình Mè.
- Không bắt buộc trẻ cho ăn, chơi hoặc chăm sóc.
- Không xây dựng căn phòng, đồ vật hay bối cảnh phức tạp. **Mè là chủ thể duy nhất.**
- Không chạy animation liên tục; Mè cũng cần có lúc ngồi yên và ngủ yên.

## 2. Nhân vật và giao diện

### Nhân vật

- Tên: **Mè**.
- Loài: mèo nhà, tạo hình lấy cảm hứng từ mèo Anh lông ngắn.
- Ngoại hình: lông xám đen, mắt hổ phách, thân hình tròn, biểu cảm thân thiện (tận dụng mẫu mèo đã có).
- Tính cách mặc định: hiền, tò mò, hơi nghịch ngợm, thích ngủ và thỉnh thoảng có hành động ngộ nghĩnh.

### Quy tắc màn hình

Màn hình dọc 240×320 chỉ hiển thị Mè trên nền trơn/ít chi tiết.

```text
┌────────────────────────┐
│                        │
│                        │
│        /\_/\           │
│       ( o.o )          │
│        > ^ <           │
│                        │
│                        │
│                        │
│                        │
└────────────────────────┘
```

1. Mè chiếm khoảng 65–85% chiều cao hữu dụng, tùy tư thế.
2. Nền kem/pastel đơn giản; có thể đổi sắc độ rất nhẹ theo ngày/đêm nhưng không thêm cảnh vật hoặc giao diện phụ.
3. Không vẽ chữ, đồng hồ, thanh trạng thái, biểu tượng điều khiển hay HUD.
4. Cảm xúc được thể hiện qua tư thế, mắt, tai, miệng, đuôi và chuyển động.
5. Hành động được kể bằng chính cơ thể Mè. Ví dụ “ăn” là cúi đầu, nhai, liếm mép; không cần vẽ bát thức ăn.

### Biểu cảm dành cho trẻ 5 tuổi

- Vui: mắt cong, miệng cười, đuôi dựng/vẫy.
- Tò mò: mắt mở lớn, đầu nghiêng, nhìn sang một bên.
- Buồn ngủ: mắt lim dim, ngáp, đầu gật nhẹ.
- Ngủ: mắt nhắm, thân cuộn hoặc nằm yên.
- Ngạc nhiên: mắt tròn, tai dựng, khựng lại một nhịp.
- Thư giãn: mắt khép hờ, tư thế mềm, đuôi thả lỏng.

Tránh biểu cảm đau đớn, sợ hãi kéo dài hoặc tuyệt vọng.

## 3. Một ngày sinh hoạt của Mè

Lịch dưới đây là **nhịp nền**, không phải kịch bản cố định. Khung giờ xác định nhóm hành vi được phép; hành động cụ thể và thời lượng được chọn ngẫu nhiên.

| Giờ địa phương | Nhịp sinh hoạt | Hành động có thể chọn |
|---|---|---|
| 05:00–07:00 | Thức dậy | Mở mắt từ từ, ngáp, vươn vai, ngồi dậy, rửa mặt |
| 07:00–08:30 | Ăn sáng | Cúi đầu ăn, nhai, liếm mép, nghỉ sau ăn |
| 08:30–10:30 | Hoạt động sáng | Chơi với đuôi, vờn chân, nhảy nhẹ, liếc quanh |
| 10:30–12:00 | Chải chuốt/nghỉ | Liếm chân, rửa mặt, liếm lông, nằm nghỉ |
| 12:00–14:00 | Ngủ trưa | Nằm nghiêng, cuộn tròn, ngủ yên |
| 14:00–16:30 | Tỉnh dậy/khám phá | Ngáp, duỗi chân, nghiêng đầu, nhìn quanh, chơi ngắn |
| 16:30–18:00 | Ăn chiều | Cúi đầu ăn, nhai, liếm mép, uống nước nếu có asset |
| 18:00–21:00 | Hoạt động chiều tối | Chơi, rửa mặt, ngồi yên, nằm thư giãn |
| 21:00–23:00 | Chuẩn bị ngủ | Ngáp, lim dim, đổi tư thế, cuộn tròn |
| 23:00–05:00 | Ngủ đêm | Ngủ cuộn tròn/nằm nghiêng; thỉnh thoảng trở mình |

Mè có thể thức/ngủ lệch nhẹ để tránh cảm giác máy móc. Không chuyển trạng thái đúng mốc giờ nếu đang giữa animation.

## 4. Thư viện hành vi

| Nhóm | Hành vi | Mức độ ưu tiên |
|---|---|---|
| Idle/bình thường | Chớp mắt, liếc trái/phải, nghiêng đầu, nhìn xa, vẫy đuôi nhẹ | Rất cao |
| Thức dậy | Mở mắt từ từ, ngáp, vươn vai, ngồi dậy | Cao vào sáng/sau ngủ |
| Vệ sinh | Liếm chân, rửa mặt, liếm ngực, liếm lông | Cao khi thức |
| Vui chơi | Chơi với đuôi, vờn chân, nhảy nhẹ, giật mình vui vẻ | Trung bình khi tỉnh táo |
| Ăn uống | Cúi đầu ăn, nhai, liếm mép, uống nước | Theo khung giờ ăn |
| Nghỉ ngơi | Ngồi yên, nằm xuống, đổi tư thế, duỗi chân | Cao khi năng lượng thấp |
| Ngủ | Cuộn tròn, nằm nghiêng, ngủ sâu, trở mình | Theo lịch ngủ |
| Hành động hiếm | Hắt hơi, giật mình nhẹ, ngáp liên tiếp, nhìn xa xăm | Thấp |

### Hành vi hiếm (rare moments)

- Hắt hơi một cái rồi chớp mắt ngơ ngác.
- Đang nhìn thẳng thì đột nhiên nghiêng đầu.
- Đang ngồi thì quay đầu nhìn đuôi.
- Ngáp thật dài.
- Đang ngủ thì giật tai hoặc trở mình.
- Đang rửa mặt thì dừng lại, nhìn thẳng vài giây.

Tần suất khởi đầu: khoảng 1–3 lần mỗi giờ thức, có giới hạn cooldown. Hành vi hiếm không được lấn át hoạt động thường ngày.

## 5. Mô hình hành vi: lịch nền + state machine + random có trọng số

Không viết một chuỗi animation tuyến tính cho cả ngày. Dùng state machine nhỏ kết hợp bộ chọn hành vi có trọng số.

### Trạng thái cấp cao

- `WAKE`: chuyển từ ngủ sang thức.
- `AWAKE`: đang thức; có thể idle, grooming, play, observe.
- `EATING`: ăn trong khung giờ ăn.
- `REST`: nghỉ, nằm hoặc ngồi yên.
- `SLEEPY`: buồn ngủ, ngáp, lim dim, chuẩn bị ngủ.
- `SLEEP`: ngủ.

Không cần trạng thái riêng cho mọi animation nhỏ. `blink`, `look_left`, `look_right` là hành vi con của `AWAKE` hoặc `REST`.

### Luồng khái quát

```text
SLEEP --đến giờ thức--> WAKE --> AWAKE
                                  |  \
                           giờ ăn |   \ mệt/đến giờ ngủ
                                  v    v
                               EATING SLEEPY --> SLEEP
                                  |               |
                                  v               | đến giờ thức
                                 REST <-----------+
                                  |
                                  +------> AWAKE
```

### Thời lượng hành động khởi đầu

| Loại | Thời lượng gợi ý |
|---|---:|
| Chớp mắt/liếc mắt | 0,2–1,5 giây |
| Nghiêng đầu/nhìn quanh | 1–3 giây |
| Rửa mặt/liếm chân | 4–10 giây |
| Chơi ngắn | 3–8 giây |
| Ăn | 8–18 giây |
| Ngáp/vươn vai | 2–5 giây |
| Chuyển tư thế nằm | 2–4 giây |
| Idle sau hành động | 5–25 giây |
| Ngủ | Theo lịch; không phát animation liên tục |

Các giá trị là cấu hình ban đầu để tinh chỉnh.

### Trọng số chọn hành vi mẫu khi `AWAKE`

| Hành vi | Trọng số tương đối |
|---|---:|
| Idle/chớp mắt/nhìn quanh | 35 |
| Grooming/rửa mặt/liếm lông | 20 |
| Chơi với đuôi/vờn chân | 15 |
| Nằm nghỉ/duỗi chân | 15 |
| Quan sát/nghiêng đầu | 10 |
| Hành động hiếm | 5 |

Khi gần giờ ngủ hoặc năng lượng thấp, tăng trọng số nghỉ và giảm trọng số chơi. Sau khi chơi, tạm giảm xác suất chọn chơi lần nữa.

### Chống lặp và tạo nhịp tự nhiên

1. Loại hành động không hợp lệ với trạng thái hiện tại.
2. Giảm mạnh trọng số hành động vừa thực hiện.
3. Giảm nhẹ trọng số 2 hành động gần nhất.
4. Áp dụng điều chỉnh theo lịch và môi trường.
5. Chọn theo weighted random.

Chỉ cần lưu `lastAction` và ring buffer 3–5 hành động gần nhất; không cần lịch sử dài hạn.

## 6. Tác động của môi trường thật

Môi trường **không tạo thêm giao diện**. Môi trường chỉ điều chỉnh hành vi và tư thế của Mè.

### Nhiệt độ phòng (DHT21)

Các ngưỡng là giá trị gameplay ban đầu, không phải ngưỡng y tế cho mèo thật.

| Nhiệt độ | Điều chỉnh hành vi |
|---|---|
| Dưới 18°C | Tăng khả năng cuộn tròn/nằm nghỉ; giảm nhảy/chơi |
| 18–27°C | Bình thường |
| 27–30°C | Tăng khả năng nằm duỗi; giảm hoạt động mạnh |
| Trên 30°C | Ưu tiên nằm duỗi/nghỉ; giảm mạnh xác suất chơi |

Dùng hysteresis và thời gian duy trì trước khi đổi nhóm nhiệt độ để Mè không liên tục đổi tư thế khi nhiệt độ dao động nhỏ.

### Độ ẩm phòng

| Độ ẩm | Điều chỉnh hành vi |
|---|---|
| Dưới 35% | Có thể tăng nhẹ nghỉ ngơi/liếm mép |
| 35–70% | Bình thường |
| Trên 70–75% | Tăng nghỉ, giảm chơi mạnh |

Dữ liệu DHT21 lỗi hoặc bất thường thì bỏ qua tác động môi trường, giữ hành vi mặc định.

### Thời tiết ngoài trời (Open-Meteo)

Không vẽ mưa, mây, mặt trời, cửa sổ. Chỉ điều chỉnh xác suất hành vi:

| Thời tiết | Phản ứng có thể có |
|---|---|
| Nắng/ít mây | Tăng thư giãn, nằm thoải mái |
| Nhiều mây | Tăng idle/nghỉ |
| Mưa | Tăng quan sát, ngồi yên, liếc mắt tò mò |
| Giông | Có thể giật mình nhẹ rất hiếm; không sợ kéo dài |

Không cần phản ứng tức thời khi API cập nhật; chỉ áp dụng khi dữ liệu mới hợp lệ.

### Thời gian, ngày đêm, lịch âm và mặt trăng

- Dùng giờ địa phương đã đồng bộ NTP.
- Ban đêm: xác suất ngủ rất cao; hạn chế hành động hiếm.
- Sáng sớm: ưu tiên thức dậy, ngáp, vươn vai và vệ sinh.
- Chưa có NTP sau khởi động: dùng idle trung tính, không phỏng đoán giờ.
- Đêm trăng tròn: thỉnh thoảng cho Mè ngước mắt/nhìn lên lâu hơn.
- Mùng 1/rằm hoặc dịp Tết, Trung thu: có thể cho phép animation hiếm theo mùa ở phiên bản sau; MVP không cần nền lễ hội hay vật thể mới.

### Pin yếu

Pin yếu chỉ là trạng thái tiết kiệm điện của thiết bị:

- Giảm tần suất animation phụ và cập nhật màn hình.
- Không làm Mè buồn, đói hoặc bị phạt.
- Không thay đổi nhịp sinh hoạt chỉ vì pin yếu.

## 7. Animation và tài nguyên hình ảnh

### Tư thế ưu tiên

| Mã | Tư thế | Dùng cho |
|---|---|---|
| `SIT` | Ngồi | Idle, nhìn quanh, chớp mắt, nghiêng đầu |
| `LIE` | Nằm sấp/nằm duỗi | Nghỉ, thư giãn, trời nóng |
| `CURL` | Cuộn tròn | Ngủ, trời lạnh |
| `STRETCH` | Vươn vai | Thức dậy, chuyển trạng thái |
| `GROOM` | Ngồi liếm chân/rửa mặt | Vệ sinh |
| `EAT` | Cúi đầu ăn | Ăn sáng/ăn chiều |
| `PLAY` | Tư thế vờn/chơi | Chơi với đuôi, vờn chân |

Nếu thiếu bộ nhớ, `GROOM`, `EAT`, `PLAY` có thể tận dụng thân `SIT` và chỉ thay vùng đầu/chân/mắt nếu kết quả nhìn vẫn rõ.

### Các lớp sprite dùng chung

- Mắt: mở, lim dim, nhắm, liếc trái, liếc phải.
- Miệng: bình thường, cười, mở/ngáp, liếm mép (nếu cần).
- Đuôi: 4–6 frame vẫy; một frame tĩnh khi ngủ.
- Đầu/tai: nghiêng trái/phải nếu có thể tái sử dụng.

Không tạo ảnh toàn thân riêng cho mọi tổ hợp cảm xúc. Ghép tư thế + mắt + miệng + đuôi để giảm số lượng asset.

### MVP animation bắt buộc

1. Idle ngồi: chớp mắt, liếc trái/phải, vẫy đuôi.
2. Ngáp.
3. Vươn vai.
4. Rửa mặt/liếm chân.
5. Nằm nghỉ.
6. Cuộn tròn ngủ.
7. Trở mình khi ngủ.
8. Cúi đầu ăn và liếm mép.
9. Chơi với đuôi hoặc vờn chân.

Bổ sung sau MVP: hắt hơi, giật mình nhẹ, nghiêng đầu lâu, nhảy vui, chuỗi hành động hiếm theo ngày lễ.

### Nguyên tắc animation

- Chuyển động mượt, dễ đọc, không quá nhanh.
- Mỗi hành động có pose bắt đầu, pose chính và pose kết thúc.
- Tránh bật ảnh đột ngột khi chuyển tư thế; dùng frame chuyển tiếp nếu đã có.
- Không cần animation toàn thân liên tục; chỉ thay mắt/đuôi cho hành động nhỏ.
- Khi ngủ, phần lớn thời gian màn hình đứng yên; thỉnh thoảng mới trở mình/cử động tai.

## 8. Yêu cầu kỹ thuật theo giới hạn ESP8266

### Ràng buộc

- ESP8266 NodeMCU v2, 80 MHz.
- RAM trống khoảng 50 KB khi chạy theo mô tả hiện tại.
- Flash 4 MB; vùng code hiện bị giới hạn khoảng 1 MB.
- TFT ST7789 240×320 RGB565, SPI 10 MHz.
- Full framebuffer RGB565 khoảng 150 KB, không thể cấp phát trong RAM.
- Có LittleFS để lưu sprite và dữ liệu.

### Rendering

- Tiếp tục dùng dirty-rect, chỉ vẽ vùng thay đổi.
- Không tạo full-screen framebuffer.
- Không giải mã PNG/JPEG nặng tại runtime.
- Ưu tiên sprite RGB565 raw đã chuyển đổi trước bằng script Python.
- Sprite lớn: đọc theo dải nhỏ/từng dòng từ LittleFS, tránh nạp cả bộ ảnh vào RAM.
- Chớp mắt chỉ vẽ lại vùng mắt nếu có thể.
- Chuyển tư thế toàn thân: clear và vẽ lại bounding box của Mè.

### Asset trên LittleFS

Đề xuất cấu trúc; điều chỉnh theo loader hiện có:

```text
/LittleFS
  /me
    /pose
      sit.rgb565
      lie.rgb565
      curl.rgb565
      stretch.rgb565
      groom.rgb565
      eat.rgb565
      play.rgb565
    /eyes
      open.rgb565
      half.rgb565
      closed.rgb565
      left.rgb565
      right.rgb565
    /mouth
      neutral.rgb565
      smile.rgb565
      open.rgb565
    /tail
      tail_0.rgb565
      tail_1.rgb565
      tail_2.rgb565
      tail_3.rgb565
```

Không bắt buộc mỗi phần phải là file riêng nếu sprite sheet/định dạng hiện tại hiệu quả hơn.

### Vòng lặp không chặn

- Không dùng `delay()` cho animation hoặc hành vi.
- Dùng `millis()` và state machine.
- Animation không được chặn Wi-Fi, web server, NTP, báo thức hoặc đọc cảm biến.
- DHT21 đọc theo chu kỳ hợp lý; weather dùng dữ liệu gần nhất đã có.
- Tái sử dụng driver TFT, NTP, DHT, Wi-Fi và weather API hiện tại.

### Module gợi ý

```text
MePet/
  MePet.h/.cpp          // vòng đời, dữ liệu Mè
  MeSchedule.h/.cpp     // lịch sinh hoạt theo giờ
  MeBehavior.h/.cpp     // weighted random, chống lặp
  MeEnvironment.h/.cpp  // nhiệt độ, độ ẩm, thời tiết, ngày/đêm
  MeAnimation.h/.cpp    // timeline animation và pose
  MeRenderer.h/.cpp     // sprite, dirty rect, ST7789
```

Tên module chỉ là gợi ý. Ưu tiên tái sử dụng cấu trúc hiện có, không viết lại driver nếu không cần.

## 9. Dữ liệu và khôi phục sau reboot

Mè không có chỉ số chăm sóc bắt buộc. MVP không cần lưu độ no, niềm vui hoặc tình cảm.

Chỉ lưu nếu thực sự cần:

- Phiên bản cấu hình hành vi.
- Tính cách của Mè nếu sau này có nhiều tính cách.
- Thời điểm cập nhật cuối cùng nếu cần khôi phục lịch.

Không ghi LittleFS theo từng frame/hành động. Khi mất điện/khởi động lại:

1. Nếu NTP sẵn sàng, khởi tạo Mè theo giờ hiện tại.
2. Nếu giờ chưa sẵn sàng, hiển thị idle trung tính.
3. Không phát lại hàng loạt hành động đã bỏ lỡ.
4. Không phạt Mè vì thiết bị đã tắt.

## 10. Pseudocode tham khảo

### Vòng cập nhật

```cpp
void updateMe(uint32_t nowMs) {
    updateEnvironmentIfNeeded(nowMs);
    updateLocalTimeIfNeeded(nowMs);

    if (animation.isPlaying()) {
        animation.update(nowMs);
        return;
    }

    // Chỉ đánh giá/chuyển trạng thái ở ranh giới hành động,
    // không cắt ngang animation đang phát.
    state = schedule.resolveState(localTime, environment, currentState);

    Action next = behavior.chooseWeighted(
        state, localTime, environment, recentActions
    );
    animation.play(next, nowMs);
    rememberAction(next);
}
```

### Bộ chọn hành vi

```cpp
Action chooseAction(Context ctx) {
    CandidateList candidates = getValidActions(ctx.state);
    for (auto &item : candidates) {
        item.weight *= scheduleModifier(item.action, ctx.time);
        item.weight *= environmentModifier(item.action, ctx.env);
        item.weight *= repetitionPenalty(item.action, ctx.history);
    }
    return weightedRandom(candidates);
}
```

Các modifier phải có giới hạn min/max để dữ liệu lỗi không khóa hành vi. Đây là pseudocode, agent cần tích hợp theo codebase thực tế.

## 11. Lộ trình triển khai

### Giai đoạn 1 — Mè sống trên màn hình

- Dùng lại sprite hiện có.
- Tạo idle tự nhiên: chớp mắt, liếc mắt, vẫy đuôi, nghiêng đầu.
- Thêm weighted random và chống lặp.
- Có khoảng idle yên tĩnh giữa các hành động.

**Kết quả:** Mè không lặp một chuỗi animation cố định.

### Giai đoạn 2 — Nhịp sinh hoạt

- Thêm lịch thức, ăn, chơi, vệ sinh, nghỉ và ngủ.
- Thêm tư thế nằm, cuộn tròn, ngáp, vươn vai, ăn và rửa mặt.
- Dùng giờ địa phương từ NTP.
- Khởi động lại vẫn có trạng thái hợp lý.

**Kết quả:** Mè có một ngày sinh hoạt logic.

### Giai đoạn 3 — Phản ứng môi trường

- Đọc nhiệt độ/độ ẩm từ DHT21.
- Đọc thời tiết từ dữ liệu Open-Meteo hiện có.
- Điều chỉnh xác suất hành vi theo nóng/lạnh, ẩm, mưa/nắng và ngày/đêm.
- Thêm hysteresis và kiểm tra dữ liệu hợp lệ.

**Kết quả:** Mè phản ứng với môi trường thật mà không cần bối cảnh phụ.

### Giai đoạn 4 — Cá tính và khoảnh khắc hiếm

- Thêm hắt hơi, giật mình nhẹ, ngáp dài, trở mình.
- Tinh chỉnh xác suất và thời lượng.
- Có thể thêm tính cách cố định.
- Có thể thêm animation đặc biệt theo lịch âm/ngày lễ.

**Kết quả:** Mè có cá tính, tạo bất ngờ khi quan sát lâu dài.

## 12. Tiêu chí nghiệm thu

### Trải nghiệm

- [ ] Màn hình chỉ hiển thị Mè và nền đơn giản.
- [ ] Không chữ, menu, thanh chỉ số, đồng hồ hoặc nút ảo.
- [ ] Không yêu cầu trẻ tương tác để Mè tiếp tục sinh hoạt.
- [ ] Mè có thể ở yên một khoảng thời gian, không hoạt động dồn dập.
- [ ] Có thể nhận ra Mè đang vui, tò mò, vệ sinh, ăn, nghỉ hoặc ngủ qua hình ảnh.

### Hành vi

- [ ] Lịch sinh hoạt khác nhau giữa ban ngày và ban đêm.
- [ ] Có thức dậy, ăn, chơi, vệ sinh, nghỉ và ngủ.
- [ ] Hành động được chọn ngẫu nhiên có trọng số, không phải chuỗi cố định.
- [ ] Không lặp cùng hành động quá nhiều lần liên tiếp.
- [ ] Không có hành động mâu thuẫn với trạng thái (ví dụ chơi mạnh khi ngủ).
- [ ] Hành động hiếm xuất hiện thỉnh thoảng, không lấn át hoạt động thường ngày.

### Môi trường

- [ ] Nóng có thể làm Mè nằm duỗi; lạnh có thể làm Mè cuộn tròn.
- [ ] Độ ẩm và thời tiết điều chỉnh nhẹ xác suất nghỉ/hoạt động.
- [ ] Ban đêm Mè ưu tiên ngủ.
- [ ] Dữ liệu cảm biến/API lỗi không làm state machine bị kẹt.
- [ ] Có hysteresis, không chuyển trạng thái liên tục do dao động nhỏ.

### Kỹ thuật

- [ ] Không dùng full-screen framebuffer.
- [ ] Không dùng `delay()` trong luồng animation/hành vi.
- [ ] Wi-Fi, web server, NTP, báo thức và cảm biến vẫn hoạt động.
- [ ] Chỉ cập nhật vùng màn hình thay đổi.
- [ ] Không ghi LittleFS liên tục theo frame.
- [ ] RAM ổn định sau thời gian chạy dài.

## 13. Phạm vi MVP

MVP chỉ cần:

1. Một nhân vật Mè, nền trơn, không UI.
2. Nhóm trạng thái: thức, ăn, nghỉ, buồn ngủ, ngủ. Chơi và vệ sinh là hành vi con khi thức.
3. Lịch ngày/đêm theo NTP.
4. Tối thiểu 9 hành vi: idle/chớp mắt, liếc mắt, vẫy đuôi, ngáp, vươn vai, rửa mặt, ăn, nằm nghỉ, ngủ/trở mình.
5. Weighted random, thời lượng ngẫu nhiên trong khoảng cấu hình và chống lặp.
6. Phản ứng nhiệt độ đơn giản: nóng → nằm duỗi; lạnh → cuộn tròn.
7. Dirty-rect rendering, không chặn các dịch vụ hiện có.

**Chưa làm trong MVP:** điều khiển bằng nút, tương tác web với thú nuôi, chỉ số chăm sóc, vật phẩm, căn phòng, nền thời tiết, đồng hồ hiển thị, hiệu ứng lễ hội phức tạp, nhiều tính cách.

## 14. Chỉ dẫn cho coding agent

1. Trước khi sửa code, kiểm tra firmware hiện tại, driver ST7789, cơ chế sprite và dirty-rect. Tái sử dụng tối đa.
2. Giữ nguyên chức năng đồng hồ, NTP, báo thức, DHT21, Wi-Fi và Open-Meteo đang chạy.
3. Tách logic hành vi khỏi renderer. State machine không gọi lệnh vẽ TFT trực tiếp.
4. Không thêm UI/text lên màn hình Mè.
5. Không thêm cơ chế người chơi điều khiển hoặc chăm sóc Mè.
6. Ưu tiên ghép sprite hiện tại trước khi yêu cầu vẽ asset mới.
7. Nếu thiếu animation, liệt kê asset cần bổ sung và dùng placeholder hợp lý; không tự ý đổi phong cách nhân vật.
8. Gom thời lượng, trọng số, ngưỡng nhiệt độ/độ ẩm thành cấu hình dễ tinh chỉnh.
9. Không để animation chặn loop chính.
10. Sau mỗi giai đoạn, kiểm tra RAM, flash, LittleFS và thời gian vẽ thực tế trên thiết bị.

**Định nghĩa hoàn thành:** Khi bật thiết bị, trẻ nhìn thấy Mè. Mè tự sống theo giờ trong ngày, thỉnh thoảng làm những hành động ngẫu nhiên hợp lý, thay đổi hành vi theo môi trường và không cần bất kỳ thao tác nào từ trẻ.
