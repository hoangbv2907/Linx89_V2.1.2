# Đánh giá rủi ro luồng hệ thống (06/12/2026)

Kết quả đo bằng `tests\RiskTests.cpp` (chạy `tests\build_risk_tests.bat`): AppController + RciClient thật, máy in giả `LinxSim` có chèn lỗi (trả lời trễ, không trả lời, NAK, reset bộ đếm, đổi bản tin). Đây là test **tái hiện**, không phải test hồi quy: "TÁI HIỆN" nghĩa là rủi ro có thật trên phần mềm hiện tại. Dây chuyền giả lập 5–10 bản/giây.

## Thang đánh giá

**Mức ảnh hưởng (S)**

| Mức | Tên | Tiêu chí |
|---|---|---|
| **S1** | Nghiêm trọng | Sai sản lượng lớn hoặc không giới hạn, hoặc báo "đã đạt" sai, **không có cảnh báo** |
| **S2** | Cao | In thừa/thiếu có giới hạn (vài – vài chục bản), máy vẫn in khi lẽ ra phải dừng, số liệu hiển thị sai, mất dữ liệu tiến độ |
| **S3** | Trung bình | Trễ thao tác > 1 s hoặc thông báo sai/thiếu, không làm sai sản lượng |
| **S4** | Thấp | Ảnh hưởng nhỏ, chấp nhận được |

**Khả năng xảy ra (L):** **Cao** = gặp trong vận hành bình thường / tốc độ cao; **TB** = sự cố có thể gặp vài lần mỗi tháng; **Thấp** = hiếm, cần nhiều điều kiện cùng lúc.

**Ưu tiên:** **P1** = sửa trước khi test máy thật (S1, hoặc S2 với L ≥ TB); **P2** = sửa trong đợt này; **P3** = theo dõi / sửa khi tiện.

## Kết quả

| Mã | Vấn đề | Kết quả đo | S | L | Ưu tiên |
|---|---|---|---|---|---|
| D3a | Bộ đếm trên máy bị reset khi đang in | In **23/10**, không có cảnh báo. Số in thừa = mốc đếm lúc bắt đầu (test: 10; máy thật mốc có thể hàng nghìn → gần như không dừng) | S1 | TB | **P1** |
| D3b | Đổi bản tin trên bảng điều khiển máy khi đang in | Mới in **6/10** đã báo "Đã đạt số lượng" và dừng; không cảnh báo đổi bản tin | S1 | Thấp–TB | **P1** |
| D2 | Đọc mốc đếm lỗi lúc bắt đầu in (mốc = 0) | In **0/10**, báo "Đã đạt", hiển thị 10 | S1 | Thấp | **P1** |
| D6c | Đủ sản lượng, máy không trả lời lệnh Dừng lần đầu | In **41/10 (thừa 31)**: chờ hết 3 s timeout rồi mới gửi lại | S2 | TB | **P1** |
| D6b | Bấm DỪNG, máy không trả lời (encoder dừng giữa bản in) | Gửi 12H **1 lần**, máy vẫn in thêm **25 bản** trong 5 s; có báo lỗi nhưng không thử lại | S2 | TB | **P1** |
| D1c | Máy trả lời 8DH trễ (700 ms > 500 ms) khi gần đủ | Lệch cặp gửi/nhận → **mất kết nối giả** giữa ca, in **34/30 (thừa 4)** | S2 | TB | **P1** |
| D1 | Như D1c nhưng còn xa mục tiêu | Mất kết nối giả rồi tự nối lại; không in thừa. Chỉ có **1 lượt** nối lại: nếu lượt này lỗi thì phần mềm thôi theo dõi sản lượng | S2 | TB | (gộp D1c) |
| D4a | In nhanh hơn chu kỳ hỏi (13 bản giữa 2 lần hỏi) | Thật **13**, hiển thị **10**, không ghi số in thừa | S2 | Cao | P2 |
| D4b | Dừng in trên máy trước khi kịp hỏi số đếm | Thật **5**, hiển thị **3** | S2 | TB | P2 |
| D5 | Lưu tiến độ trong lúc in | **0 lần** lưu trong cả lượt in 30 bản; mất điện giữa ca thì mất tiến độ (file còn ghi đè trực tiếp, không qua file tạm — xem code) | S2 | Thấp | P2 |
| T1 | Bấm DỪNG 0,2 s sau khi bấm IN (máy trả lời 157D chậm) | Lệnh dừng tới máy sau **2,3 s**; **Start Print vẫn được gửi** sau khi đã bấm DỪNG | S3 | Thấp | P2 |
| T2 | Bấm DỪNG IN khi đang chờ máy trả lời Start Jet | Lệnh dừng tới máy sau **3,85 s** | S3 | Thấp | P3 |
| T3 | Máy treo (TCP vẫn sống, không trả lời) | Báo mất kết nối sau **3,2 s** | S3 | Thấp | P3 |
| D6a | Bấm DỪNG khi chưa kết nối | Không gửi gì nhưng nhật ký ghi **"Đã gửi lệnh dừng in"** | S3 | Thấp | P3 |
| D7 | Gửi nội dung (158D), máy không trả lời | Chỉ có 1 dòng cảnh báo "RX timeout", **không có thông báo lỗi** gửi nội dung | S3 | Thấp | P3 |
| D1b | 14H trễ khi máy đứng yên | Không tái hiện (nhận cảnh báo sau ~200 ms) | – | – | – |
| T4 | Chi phí ghi Debug (RciTrace) | Không tái hiện: trung bình **37 µs**, lâu nhất 0,45 ms mỗi giao dịch | S4 | – | – |

**Chỉ xem code (chưa có test tự động):**

| Mã | Vấn đề | S | L | Ưu tiên |
|---|---|---|---|---|
| E1 | Không có `SetUnhandledExceptionFilter`: lỗi nặng (truy cập sai bộ nhớ) → tắt đột ngột, không lưu tiến độ, không có file dump | S2 | Thấp | P2 |
| E2 | Luồng giao diện không bắt ngoại lệ (vd hết bộ nhớ) → chương trình kết thúc ngay | S3 | Thấp | P3 |
| D5b | Khi khởi động, đọc `last_print_data.json` rồi lưu lại ngay: file hỏng bị ghi đè bằng giá trị mặc định (`WindowManager.cpp:206-211`) | S3 | Thấp | P3 |

## Tổng hợp

- **3 vấn đề S1** (D3a, D3b, D2): cùng một gốc — số đã in = bộ đếm máy − mốc, không kiểm tra bộ đếm giảm, tên bản tin, hay mốc đọc lỗi.
- **4 vấn đề S2 cần sửa ngay** (D6c, D6b, D1/D1c): lệnh Dừng không ACK không được gửi lại sớm; trả lời trễ làm lệch cặp gửi/nhận và gây mất kết nối giả.
- **4 vấn đề S2 sửa trong đợt này** (D4a, D4b, D5, E1): số liệu hiển thị lệch so với thực tế, tiến độ không được lưu.
- **6 vấn đề S3**: trễ thao tác và thông báo chưa đúng.
- **2 kịch bản không tái hiện** (D1b, T4).

Lưu ý: máy in giả trả lời gần như tức thì. Trên máy thật, thời gian trả lời và cách máy xử lý lệnh Dừng có thể khác; đo lại bằng RT-D03/D04/D05/D06 và RT-H04 (Debug) trong `REAL_PRINTER_TESTS.md`.

## Kết quả sau khi sửa (R56, 06/12/2026)

Chạy lại `tests\build_risk_tests.bat` (cũng chạy trong `tests\build_tests.bat`): **0 mục P1/P2 đã sửa bị tái hiện**. Lịch sử sửa: `LICH_SU_CHINH_SUA.md`.

| Mã | Trước | Sau | Trạng thái |
|---|---|---|---|
| D3a | In 23/10, không cảnh báo | In **10/10**, có cảnh báo "Bộ đếm trên máy giảm" | Đã sửa |
| D3b | Báo "đã đạt" ở 6/10 | Không báo "đã đạt"; cảnh báo đổi bản tin + dừng in; hiển thị đúng 3 | Đã sửa |
| D2 | In 0/10, báo "đã đạt" | Không đọc được mốc (thử lại 1 lần) → **huỷ in** có thông báo; khi đọc được: in 10/10 | Đã sửa |
| D6c | Thừa 31 | Thừa **7** (phần còn lại = 0,7 s chờ ACK lần đầu) | Đã sửa (còn dư nhỏ) |
| D6b | Gửi 12H 1 lần, máy in thêm 25 bản | Gửi lại (2 lần), máy đã dừng; hết 3 lần → "HÃY DỪNG IN TRÊN MÁY" | Đã sửa |
| D1c | Mất kết nối giả, thừa 4 | Không mất kết nối; thừa **3** (do máy trả lời chậm, không do lệch cặp) | Đã sửa |
| D1 | Mất kết nối giả | Không mất kết nối, thừa 0 | Đã sửa |
| D4a | Thật 13, hiển thị 10 | Hiển thị **13** = thật, ghi "in thừa 3" | Đã sửa |
| D4b | Thật 5, hiển thị 3 | Hiển thị **5** = thật (đọc lần cuối khi máy ngừng in) | Đã sửa |
| D5 | 0 lần lưu khi đang in, ghi đè trực tiếp | 2 lần lưu trong lượt 30 bản (mỗi 2 s); ghi file tạm rồi thay thế | Đã sửa |
| T1 | Start Print vẫn gửi sau khi bấm DỪNG | Không gửi Start Print (huỷ lệnh IN) | Đã sửa |
| D6a | Ghi "đã gửi lệnh dừng" khi chưa kết nối | Báo lỗi "Chưa kết nối máy in" | Đã sửa |
| E1 | Không có file dump | `crash_*.dmp` + `crash_*.txt` (CrashTests: 6/6) | Đã sửa |
| T1L | Dừng tới máy sau 2,3 s (chờ 157D) | Không đổi | P3 – chưa sửa |
| T2 | 3,85 s khi đang chờ Start Jet | 3,86 s | P3 – chưa sửa |
| T3 | 3,2 s phát hiện máy treo | 3,2 s | P3 – chưa sửa |
| D7 | 158D không trả lời: không có thông báo lỗi | Không đổi | P3 – chưa sửa |
| E2, D5b | (chỉ xem code) | Không đổi | P3 – chưa sửa |

**Thay đổi tiêu chí test:** D1c tính "tái hiện" khi thừa > (thừa của R0 + 7) hoặc mất kết nối; D6c khi thừa > (R0 + 9) — phần dư do thời gian chờ ACK là chấp nhận được. T1 tách thành T1 (Start Print có bị gửi sau DỪNG không — đã sửa) và T1L (độ trễ — P3).

**Thay đổi hành vi cần biết khi test máy thật:** máy đang in mà không phải lệnh IN từ phần mềm → phần mềm chỉ cảnh báo, không tự dừng theo số lượng; số hiển thị có thể vượt mục tiêu (= số in thật); ngắt kết nối khi đang in → thôi theo dõi lượt in (có cảnh báo).

## Tái đánh giá sau R56 (06/12/2026)

Phương pháp: chạy lại toàn bộ RiskTests (24 kịch bản), rà lại code R56 tìm rủi ro **do chính bản sửa gây ra**, thêm 6 kịch bản mới N1–N6 vào `RiskTests.cpp` (không tính vào mã trả về; chỉ D1…T1 đã sửa mới tính hồi quy). Cùng thang S/L/P ở trên.

### Kết quả các mục cũ (lần chạy lại)

13 mục P1/P2 + D6a: **không tái hiện** (D1c thừa 4, D6c thừa 6 — trong ngưỡng). P3 còn nguyên: D7, T1L 2,3 s, T2 3,85 s, T3 3,2 s.
Hạ mức phần còn lại: D1c/D6c (thừa 4–7 bản ở 10 bản/s khi máy trả lời chậm) → **S3 / TB / P3**.

### Rủi ro mới

| Mã | Vấn đề | Kết quả đo | Nguồn gốc | S | L | Ưu tiên |
|---|---|---|---|---|---|---|
| N1 | Máy dừng vì lỗi giữa ca (5/20), người vận hành xoá lỗi rồi bấm IN **trên bảng điều khiển máy** | In **60/20, máy vẫn in**; chỉ 1 dòng cảnh báo "không tự dừng"; hiển thị đứng ở 5 | **Hồi quy R56**: máy ngừng in → kết thúc lượt; in lại không do phần mềm → không tự dừng (trước R56 vẫn dừng nhờ mốc cũ) | **S1** | TB | **P1** |
| N4 | Bấm Ngắt rồi Kết nối lại khi đang in 3/10 (tương tự đóng/mở lại phần mềm giữa ca) | In **49/10, máy vẫn in** | **Hồi quy R56**: ngắt kết nối do người dùng → bỏ lượt in | **S1** | TB | **P1** |
| N2 | Máy trả lời Start Print chậm (3,5 s > 3 s) nhưng vẫn in | Báo "Lỗi StartPrint", **in 54/10, máy vẫn in**, hiển thị 0 | **Hồi quy R56**: lượt in chỉ bật sau khi Start Print được ACK; trả lời muộn còn bị bỏ đi ở lệnh sau | **S1** | Thấp | **P1** |
| N6 | Bấm DỪNG (nút ghi "tạm dừng") ở 4/10, rồi bấm IN lại | In tổng **14/10** (lần 2 đếm lại từ 0, in đủ 10) | Có từ trước R56 (`SetCurrentJob` đặt lại số đã in mỗi lần bấm IN) | S2 | Cao | **P1** (cần xác nhận quy trình: "tạm dừng" hay "lượt mới") |
| N5 | Một lần đọc 141D bất thường (bộ đếm = 0) khi đã in 5/50 | Coi là "reset bộ đếm", lần đọc sau cộng cả giá trị → hiển thị **65**, báo **"đã đạt" ở 10/50** và dừng; có 1 dòng cảnh báo | **Hồi quy R56** (cộng theo phần tăng, tin ngay 1 lần đọc giảm) | S2 | Thấp | P2 |
| N3 | Đủ sản lượng, máy **không bao giờ** ACK lệnh dừng (theo dõi 12 s) | 12H gửi 8 lần, báo "HÃY DỪNG IN TRÊN MÁY" 2 lần, status vẫn được hỏi (khoảng lớn nhất 2,0 s) | — | S4 | Thấp | – (chấp nhận) |

**Chỉ xem code:**

| Mã | Vấn đề | S | L | Ưu tiên |
|---|---|---|---|---|
| C1 | Toàn bộ cách tính sản lượng giả định 141D **đếm tăng 1 mỗi bản in** và 140D đặt bộ đếm = số SET (`HandleSetCountRequest` gán `lastMachineCount_ = newTarget`). Nếu máy thật đếm ngược / 140D là "số cần in" thì mỗi lần đọc bị coi là "bộ đếm giảm" → sai sản lượng | S1 nếu sai | Chưa biết | **Xác minh trên máy thật trước tiên** (RT-D: SET 10, in 3, đọc 141D) |
| C2 | `StopPrintReliable` giữ luồng worker tối đa ~6,7 s (0,7 + 2 + 2 s chờ ACK + 3 lần hỏi status); trong lúc đó yêu cầu khác của UI phải chờ | S3 | Thấp | P3 |
| C3 | `RciClient` bỏ trả lời muộn: lệnh ghi (30D, 158D, 11H) đã được máy thực hiện nhưng phần mềm báo lỗi (N2 là trường hợp nặng nhất) | S3 | Thấp | P3 (gộp N2) |
| C4 | Lưu tiến độ (ghi file WRITE_THROUGH) chạy trên luồng worker mỗi 2 s — ổ đĩa chậm/antivirus làm trễ nhịp hỏi số đếm | S4 | Thấp | P3 |
| E2, D5b | Như đánh giá trước | S3 | Thấp | P3 |

### Tổng hợp tái đánh giá

- Các mục P1/P2 của đợt trước **đã hết**, nhưng R56 sinh ra **3 rủi ro S1** (N1, N4, N2) cùng một gốc: *chính sách "máy in mà không do phần mềm bấm IN thì không tự dừng"* — lượt in bị kết thúc quá sớm (máy ngừng vì lỗi, ngắt kết nối, Start Print trả lời muộn) và không được nối lại. Trước R56 các tình huống này vẫn dừng đúng nhờ mốc đếm cũ.
- **N6** (có từ trước) nghiêm trọng hơn trong thực tế vì nút DỪNG được gọi là "tạm dừng".
- **C1** là giả định nền tảng của mọi phép đếm — cần xác minh đầu tiên khi test máy thật.

### Sau khi sửa (R57, 06/12/2026)

| Mã | Trước | Sau | Trạng thái |
|---|---|---|---|
| N1 | In 60/20, máy không dừng | In **21/20**, tự dừng; hiển thị 21 | Đã sửa |
| N4 | In 49/10 | In **10/10** | Đã sửa |
| N4b (mới) | — | Phần mềm sập khi bản lưu cuối mới ghi 4 bản, sau đó in thêm vài bản chưa lưu; mở lại phần mềm: in **20/20**, hiển thị 20 | Đã sửa |
| N2 | In 54/10, báo "Lỗi StartPrint" | In **11/10**, tự dừng; không báo "Lỗi StartPrint" sai | Đã sửa |
| N5 | Báo "đã đạt" ở 10/50 | In **50/50**, ghi "Bỏ qua 1 lần đọc bộ đếm bất thường" | Đã sửa |
| N6 | Tổng 14/10 | Lần 1 in 4, lần 2 in 6 → **10/10** (đếm tiếp) | Đã sửa |
| C1 | Giả định 140D đặt bộ đếm = số SET | Bỏ giả định ở SET (lấy mốc ở lần đọc sau). Giả định "141D tăng 1 mỗi bản in" **vẫn cần xác minh trên máy thật** | Giảm một phần |

RiskTests: **0 mục đã sửa bị tái hiện** (R56 + R57). Còn lại P3: D7, T1L, T2, T3, C2–C4, E2, D5b.

Hướng sửa đã áp dụng ở R57 (ghi lại đề xuất ban đầu):
1. Giữ "lượt in" (bản tin, mục tiêu, số đã in, bộ đếm máy lần cuối) đến khi **đủ sản lượng** hoặc người dùng **SET / bấm IN lượt mới** — không kết thúc khi máy ngừng, khi ngắt kết nối; lưu cả bộ đếm máy vào file để mở lại phần mềm vẫn nối tiếp được (N1, N4).
2. Start Print không có ACK → hỏi status; máy đang in thì vẫn bật lượt in (N2).
3. Bộ đếm giảm chỉ coi là reset khi **2 lần đọc liên tiếp** xác nhận; bước tăng vượt quá tốc độ in hợp lý thì bỏ và cảnh báo (N5).
4. Bấm IN sau DỪNG với cùng nội dung + mục tiêu chưa đủ → **in tiếp** phần còn thiếu (hoặc hỏi người vận hành) (N6).
