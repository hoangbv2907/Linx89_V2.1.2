# Lịch sử chỉnh sửa theo phiên

Mỗi phiên chỉnh sửa ghi: ngày, yêu cầu, các thay đổi (mã `Rnn`), file chính, kết quả kiểm tra.
Chi tiết từng mã xem `CHANGELOG.md`; trong code tìm chuỗi `[YYYY-MM-DD Rnn]`.
Phiên mới nhất ở trên cùng. Khi có phiên mới: thêm một mục "Phiên N" lên đầu theo đúng mẫu dưới.

| Phiên | Ngày | Mã | Chủ đề |
|---|---|---|---|
| 22 | 2026-12-14 | R63 | Bản quyền mặc định 2000 giờ, mã gia hạn đặt lại (không cộng dồn) |
| 21 | 2026-12-14 | R62 | Bản tin nhiều remote field: 1–4 dòng nhập, một lệnh 158D |
| 20 | 2026-12-14 | R61 | In bù in tiếp, màu cảnh báo/lỗi, nhật ký vận hành / kỹ thuật |
| 19 | 2026-12-13 | R60 | Cảnh báo hộp mực/dung môi (174D), điều kiện khởi động jet |
| 18 | 2026-12-10 → 13 | R59 | Đánh giá + sửa lỗi theo dữ liệu máy in thật (141D, 97D, kết nối, chờ jet) |
| 17 | 2026-12-06 | — | Xuất hướng dẫn IP tĩnh sang Word (`HUONG_DAN_IP_TINH.docx`) |
| 16 | 2026-12-06 | — | Thêm danh sách lệnh ping kiểm tra kết nối vào hướng dẫn IP tĩnh |
| 15 | 2026-12-06 | — | Hướng dẫn đặt IP tĩnh cho máy chủ |
| 14 | 2026-12-06 | — | Ghi chú dữ liệu request RCI để đối chiếu khi debug |
| 13 | 2026-12-06 | R58 | Sửa "Tự cuộn xuống" trong cửa sổ Debug |
| 12 | 2026-12-06 | R57 | Sửa N1 N2 N4 N5 N6: lượt in bền vững, tạm dừng / in tiếp |
| 11 | 2026-12-06 | — | Tái đánh giá rủi ro sau R56 (thêm kịch bản N1–N6) |
| 10 | 2026-12-06 | R56 | Sửa rủi ro P1/P2 (sản lượng, lệnh dừng, trả lời trễ, lưu tiến độ, bắt lỗi nặng) |
| 9 | 2026-12-06 | — | Đánh giá luồng hệ thống, test tái hiện rủi ro, thang mức độ nghiêm trọng |
| 8 | 2026-12-04 | R55 | Chức năng Debug gửi/nhận RCI trong Cài đặt |
| 7 | 2026-11-23 → 24 | R46–R54 | Mật khẩu cố định, phân quyền đơn giản, tự đọc field, rút gọn nhật ký, giảm in thừa |
| 6 | 2026-11-23 | R44–R45 | Chọn bản tin từ danh sách, phân quyền 2 mức |
| 5 | 2026-11-22 | R43 | Giao diện co giãn, gộp chức năng vào ⚙ Cài đặt |
| 4 | 2026-11-22 | R41–R42 | Lưu nhật ký, giới hạn thời gian sử dụng + mã gia hạn |
| 3 | 2026-11-18 | R33–R40 | Sửa theo kết quả thử máy in thật |
| 2 | 2026-11-16 | R18–R32 | Độ tin cậy luồng worker, test với máy in giả, đóng gói |
| 1 | 2026-11-13 | R01–R17 | Sửa theo tài liệu RCI, unit test khung truyền |

Commit git: `3a62504` 2026-11-20 (khởi tạo) · `cb01307` 2026-11-22 · `62d8bf8` 2026-11-24 · `5fcbd89` 2026-11-24. Phiên 8–22 **chưa commit**.

---

## Phiên 22 — 2026-12-14 — R63 bản quyền

**Yêu cầu:** số giờ bản quyền không đếm theo thời gian thực từ lúc cài, không cộng dồn khi gia hạn; mặc định 2000 giờ. Xác nhận: chỉ đếm khi phần mềm chạy; mã gia hạn đặt lại; 2000 giờ chỉ cho máy cài mới.

**Thay đổi (R63):** xem CHANGELOG lô 15.

**Kiểm tra:** LicenseTests 56/0; build Release RC=0.

---

## Phiên 21 — 2026-12-14 — R62 bản tin nhiều remote field

**Yêu cầu:** bản tin có nhiều remote field → mỗi trường một dòng nhập; tối đa 4 trường, số dòng theo bản tin đang chọn; trường trống gửi khoảng trắng.

**Thay đổi (R62):** xem CHANGELOG lô 14. Giữ `remoteFieldName/remoteFieldMax` (= trường thứ nhất) và `UploadRemoteFieldData(tên, giá trị)` để tương thích.

**Kiểm tra:** toàn bộ `build_tests.bat` đạt (TC-PRD-07: nay phần mềm tự chặn trước thay vì gửi rồi bị NAK 63; TC-MSG-04 khớp câu báo đã được người dùng sửa tay); RemoteFieldsTests 70; build Release không lỗi. Chưa kiểm chứng 158D nhiều cặp trên máy thật.

---

## Phiên 20 — 2026-12-14 — đánh giá chạy thử máy thật + R61

**Chạy thử máy thật 14/12** (trace `14122026w.docx`): bộ đếm 141D TĂNG từ giá trị 140D vừa đặt (20→40, 25→50), tự dừng đúng 20 và 25 bản; 174D có hỗ trợ (8 byte); jet bật ~3 ph 17 s, tắt ~2 ph 47 s; bản tin tên có dấu ("Bản tin_1") bị NAK 36 vì 97D trả ký tự có dấu thành dấu cách. 174D mask1 bit 24/25 bật/tắt thất thường trong khi máy vẫn khởi động jet và in bình thường - chờ người dùng xác nhận (có thể R60 chặn Bật jet nhầm).

**Yêu cầu:** (1) in bù không bắt SET lại, in tiếp từ số đã in, mở nút điều chỉnh khi jet tắt; (2) cảnh báo chữ vàng đậm, lỗi đỏ; (3) nhật ký chỉ hiện thông tin vận hành, thông tin khác chỉ khi bật Debug RCI (chỉ dòng mới); (4) máy tự tắt nguồn sau khi dừng jet - đã tra tài liệu (93D/94D Auto Power Down; KHÔNG dùng 95D trên 8900), người dùng chọn bỏ qua.

**Thay đổi (R61):** xem CHANGELOG lô 13.

**Kiểm tra:** toàn bộ `build_tests.bat` (TEST_PORT=29243) đạt sau khi cập nhật TC-MSG-04; FluidPrintTests 23 kiểm tra; build Release không lỗi.

---

## Phiên 19 — 2026-12-13 — R60 (mực / dung môi / hộp mực, khởi động jet)

**Yêu cầu:** máy hết mực/dung môi nhưng phần mềm không đọc được; ngày 12/12 màn hình máy báo Scheduled Maintenance + không tìm thấy hộp mực + không tìm thấy hộp dung môi; kiểm tra tài liệu MP65969-7 (bản .docx người dùng gửi); máy không khởi động jet khi bình mực/dung môi không còn; **các cảnh báo 174D mask 1 bit 24–29 và mask 2 bit 0–1 làm máy không khởi động jet → phải đọc trước khi khởi động jet**.

**Phát hiện:** 14H thật lúc đó chỉ có bit 6 (đúng = Scheduled Maintenance); thiếu hộp nằm ở lệnh 174D (Enhanced Error Request, Table 2-12). Tài liệu: nên kiểm tra bit 3/4 trước Start Jet; máy kiểm tra sau khi ACK và huỷ khởi động nếu thấp; C-STATUS 47/48 = Jet command Ink/Solvent low. Code cũ: không hỏi 174D, không kiểm tra trước khi khởi động jet, máy huỷ khởi động thì treo "Đang khởi động Jet..." tới hết thời gian chờ.

**Thay đổi (R60):** xem CHANGELOG lô 12.

**Kiểm tra:** toàn bộ `build_tests.bat` đạt (chạy với `TEST_PORT=29143` vì cổng 29043 đang có trình giả lập Python của người dùng); `FluidTests` 28 kiểm tra; build Release không cảnh báo. Lưu ý: TC-SEQ-03 có 1 lần FAIL rồi các lần sau đạt (nghi chập chờn do thời gian dưới ASan) — theo dõi thêm.

**Cần kiểm chứng trên máy thật:** 174D trả lời đúng định dạng 8 byte; tháo hộp mực → bit 24 bật; bấm Bật jet → phần mềm không gửi 0F và báo lý do.

---

## Phiên 18 — 2026-12-10 → 13 — R59 (theo dữ liệu máy in thật)

**Yêu cầu:** thử máy thật báo lỗi "97D độ dài 44 byte không khớp" và "không đọc được 141D"; đánh giá ảnh hưởng tới timer; viết test đánh giá (chưa sửa code); đánh giá `logs/` (rci_trace 07/12, 12/12, events); sửa lần lượt các mục, **giữ mục 6 (thử in thật) chờ kiểm chứng**.

**Phát hiện từ hex thật:**
- 97D = `'M'` + số bản tin 2 byte + n × 41 (3 / 44 / 946 byte) — code cũ không đọc được cả 3.
- 141D (tên toàn 0) chỉ trả 4 byte bộ đếm, không có tên → code cũ luôn lỗi → **nút IN bị chặn** (trace không có 11H).
- 192.168.0.1 nhận TCP nhưng không trả lời RCI → phần mềm treo ~8,5 s mỗi vòng và tự kết nối lại vô hạn.
- Jet khởi động 4,5–5,3 phút > thời gian chờ 5 phút. Máy trả lời 0–13 ms (97D 946 byte: 5–323 ms).

**Thay đổi (R59):** đọc 141D ≥ 4 byte; nhận biết đổi bản tin qua bộ đếm bất thường; đọc 97D theo định dạng thật, chờ 1000 ms; chỉ coi là kết nối khi 14H trả lời; chờ jet 10 phút; LinxSim + test theo định dạng thật (`Msg97DTests` 72 kiểm tra với khung hex thật, RiskTests D3c). Chi tiết: CHANGELOG lô 11.

**Kiểm tra:** toàn bộ `build_tests.bat` đạt (RiskTests: 0 mục đã sửa bị tái hiện, 26 kịch bản); build Release không cảnh báo.

**Còn chờ (mục 6):** in thật trên máy để xác nhận bộ đếm tăng khi in, tự dừng khi đủ, in tiếp sau DỪNG.

---

## Phiên 17 — 2026-12-06 — Hướng dẫn IP tĩnh dạng Word (không đổi code chương trình)

**Yêu cầu:** chuyển hướng dẫn IP tĩnh thành file Word.

**Kết quả:** `HUONG_DAN_IP_TINH.docx` (A4, lề 2 cm, 4 trang) từ `HUONG_DAN_IP_TINH.md` (mục 1–4): tiêu đề, danh sách đánh số, bảng có hàng tiêu đề lặp lại khi sang trang, khối lệnh nền xám font Consolas, ghi chú, chân trang "Trang x / y". Đã mở bằng Word, xuất PDF và xem lại từng trang. File `.md` vẫn là bản gốc; sửa `.md` thì cần xuất lại `.docx`.

---

## Phiên 16 — 2026-12-06 — Lệnh ping kiểm tra kết nối (không đổi code chương trình)

**Yêu cầu:** thêm danh sách các kiểu lệnh ping để kiểm tra kết nối.

**Kết quả:** `HUONG_DAN_IP_TINH.md` (lúc này chỉ còn mục 1–3, giữ nguyên) thêm **mục 4**: kiểm tra 4 bước từ gần đến xa (127.0.0.1 → IP máy tính → máy in → cổng 29043), bảng các kiểu ping (`-n`, `-t`, `-4`, `-S`, `-w`, `-l`, `-f`, `-a`), ghi ping liên tục kèm giờ ra file bằng PowerShell để bắt lỗi chập chờn, lệnh hỗ trợ (`ipconfig`, `Test-NetConnection`, `Test-Connection`, `arp`, `tracert`), bảng đọc kết quả và tiêu chí đạt. Sửa tham chiếu "mục 5" → "mục 4" ở bước 8 mục 3.

---

## Phiên 15 — 2026-12-06 — Hướng dẫn đặt IP tĩnh (không đổi code chương trình)

**Yêu cầu:** tạo hướng dẫn chỉnh sửa IP tĩnh ở máy chủ.

**Kết quả:** `HUONG_DAN_IP_TINH.md`: xác định IP máy in, chọn IP máy tính cùng dải, đặt IP tĩnh bằng giao diện (`ncpa.cpl`) và bằng lệnh (`netsh`), kiểm tra `ipconfig` / `ping` / `Test-NetConnection -Port 29043`, nhập IP vào Linx Controller (màn hình chính, ⚙ Cài đặt › Kết nối), máy có 2 card mạng, tường lửa, bảng xử lý sự cố, trả về DHCP, phiếu ghi cấu hình hiện trường. README thêm liên kết.

---

## Phiên 14 — 2026-12-06 — Ghi chú dữ liệu request RCI (không đổi code chương trình)

**Yêu cầu:** tạo file note liệt kê các dữ liệu request để đối chiếu khi debug.

**Kết quả:** `GHI_CHU_DU_LIEU_RCI.md`: cách đọc dòng Debug/CSV, cấu trúc khung + checksum + ESC đôi, bảng 12 lệnh phần mềm gửi (dữ liệu gửi/trả lời, thời gian chờ, khi nào gửi), khung hex mẫu TX/RX, trình tự lệnh theo từng thao tác, bảng jetState/printState/bit cảnh báo/P-STATUS/C-STATUS, dấu hiệu bất thường. Khung mẫu sinh bằng code thật qua công cụ mới `tests/GenRciExamples.cpp`. README thêm liên kết.

---

## Phiên 13 — 2026-12-06 — R58: "Tự cuộn xuống" trong cửa sổ Debug

**Yêu cầu:** chức năng tự cuộn trong màn hình debug không hoạt động.

**Nguyên nhân:** `AppendText` gửi `EM_SCROLLCARET` trong lúc ô văn bản đang tắt vẽ lại (`WM_SETREDRAW FALSE`) nên ô Edit không cập nhật vị trí cuộn; lệnh này còn dựa vào con trỏ soạn thảo, không chạy khi ô không có focus (cửa sổ Debug mở không kích hoạt).

**Sửa:** bật vẽ lại trước rồi mới cuộn, dùng `WM_VSCROLL SB_BOTTOM`; khi tắt tự cuộn giữ nguyên vị trí đang đọc và vùng bôi đen. File: `src/ui/dialogs/RciDebugWindow.cpp`.

**Test:** mới `tests/DebugWindowTests.cpp` (mở cửa sổ Debug thật, ghi dữ liệu, kiểm tra dòng cuối có hiện). Trước khi sửa: 4/11 kiểm tra lỗi (tái hiện đúng lỗi); sau khi sửa: 11/11. Toàn bộ bộ test: 0 lỗi; RiskTests 0 mục đã sửa bị tái hiện.

---

## Phiên 12 — 2026-12-06 — R57: lượt in bền vững, tạm dừng / in tiếp

**Yêu cầu:** sửa N1, N4, N2, N5. Với N6: khi bắt đầu in trở lại thì phải đếm tiếp từ lần tạm dừng trước đó.

**Thay đổi**

| Mục | Cách sửa | File |
|---|---|---|
| N1, N4 | Lượt in không đóng khi máy ngừng in / ngắt kết nối; máy in lại (từ bảng điều khiển hoặc sau khi nối lại) thì đếm tiếp, cho phép gửi lại lệnh dừng khi đủ. Lượt in được lưu (`jobActive`, `jobContent`, `jobMessage`, `machineCount`) và khôi phục khi mở lại phần mềm | `AppController.cpp/.h`, `PrintPersistData.h`, `PrintPersistStorage.cpp` |
| N2 | Bật lượt in trước khi gửi Start Print; không có ACK → hỏi trạng thái: đang in thì theo dõi tiếp, không đọc được thì báo kiểm tra máy (lượt vẫn mở) | `AppController.cpp` (`HandleStartPrintRequest`) |
| N5 | Bộ đếm giảm hoặc tăng vọt (> 20 + 100 bản/s × thời gian) phải được lần đọc kế tiếp xác nhận; 1 lần đọc sai bị bỏ qua, có cảnh báo | `AppController.cpp` (`ReadPrintCount`) |
| N6 | Bấm IN lại cùng nội dung + cùng bản tin khi chưa đủ → **in tiếp** từ số đã in ("▶️ In tiếp: đã in X/Y"); nội dung/bản tin khác → lượt mới (ghi rõ bỏ tiến độ cũ); SET = lô mới | `AppController.cpp` |
| Kèm | Đổi bản tin trên máy: tạm ngừng đếm thay vì đóng lượt; SET không giả định 140D đặt bộ đếm (C1); `SavePrintDataOnExit` không chạy từ luồng UI khi worker đang chạy (tránh tranh chấp dữ liệu), SET tự lưu trên worker | `AppController.cpp`, `WindowManager.cpp` |

**Thay đổi hành vi:** bấm DỪNG = tạm dừng; bấm IN lại = in tiếp phần còn thiếu. Muốn bắt đầu lô mới cùng nội dung: bấm SET. Đã đủ sản lượng mà máy bị bấm in lại trên bảng điều khiển → phần mềm gửi lệnh dừng (cho tới khi SET lô mới).

**Test:** RiskTests thêm N4b (phần mềm sập rồi mở lại) và chèn lỗi "8DH báo 0"; N1 in 21/20, N2 11/10, N4 10/10, N4b 20/20, N5 50/50, N6 4+6 = 10/10. Tất cả bộ test: 0 lỗi; ManualFlowTests 43 ca 0 FAIL; RiskTests 0 mục đã sửa bị tái hiện. Build Release OK, chạy/đóng exe bình thường.

---

## Phiên 11 — 2026-12-06 — Tái đánh giá rủi ro sau R56 (không đổi code chương trình)

**Yêu cầu:** thực hiện tái đánh giá rủi ro.

**Thay đổi:** `tests/RiskTests.cpp` thêm kịch bản N1–N6 và chèn lỗi "8DH báo bộ đếm = 0" (`zeroCount8D`); N* chỉ báo cáo, không tính vào mã trả về. `tests/RISK_ASSESSMENT.md` thêm mục "Tái đánh giá sau R56".

**Kết quả:** 0 mục P1/P2 cũ tái hiện. Rủi ro mới: **N1, N4, N2 (S1, hồi quy do R56)** — máy ngừng vì lỗi rồi in lại từ bảng điều khiển / ngắt-nối lại giữa ca / Start Print trả lời muộn → phần mềm không tự dừng (in 60/20, 49/10, 54/10); **N6 (S2, có từ trước)** — DỪNG ("tạm dừng") rồi IN lại in đủ mục tiêu lần nữa (14/10); **N5 (S2, hồi quy)** — 1 lần đọc bộ đếm bất thường làm báo "đã đạt" ở 10/50; N3 chấp nhận được. Chỉ xem code: C1 (giả định chiều đếm 141D/140D — xác minh trên máy thật trước tiên), C2–C4 (P3). Chưa sửa; hướng sửa đề xuất trong `RISK_ASSESSMENT.md`.

---

## Phiên 10 — 2026-12-06 — R56: sửa các mục P1/P2

**Yêu cầu:** sửa các mục P1, P2 trong `tests/RISK_ASSESSMENT.md`; lưu lịch sử chỉnh sửa theo phiên vào file riêng (file này).

**Thay đổi**

| Mục | Vấn đề | Cách sửa | File |
|---|---|---|---|
| D3a (P1) | Bộ đếm máy reset khi đang in → in không dừng | Đếm theo **phần tăng** của 141D giữa 2 lần đọc; bộ đếm giảm → cảnh báo, cộng tiếp từ giá trị mới | `AppController.cpp` (`ReadPrintCount`) |
| D3b (P1) | Đổi bản tin trên máy → báo "đã đạt" sai | So tên bản tin 141D với bản tin lúc bắt đầu; khác → cảnh báo, thôi đếm, dừng in | `AppController.cpp` |
| D2 (P1) | Mốc đếm đọc lỗi = 0 → báo "đã đạt" ngay | Mốc bắt buộc: thử lại 1 lần (1 s), vẫn lỗi → huỷ in, báo lỗi | `AppController.cpp` (`HandleStartPrintRequest`) |
| D6b, D6c (P1) | Lệnh dừng không ACK không gửi lại / gửi lại quá muộn | `StopPrintReliable`: chờ ACK 0,7 s → hỏi trạng thái → gửi lại (2 s), tối đa 3 lần; thất bại → "HÃY DỪNG IN TRÊN MÁY" | `AppController.cpp`, `RciClient.cpp/.h` (`StopPrint(timeoutMs)`) |
| D1, D1c (P1) | Trả lời trễ làm lệch cặp gửi/nhận → mất kết nối giả | Trước khi gửi xả dữ liệu còn trong socket; bỏ khung trả lời có mã lệnh khác lệnh đang chờ (ghi cảnh báo) | `RciClient.cpp` (`SendFrameImpl`, `TryGetCmdIdFromReply`) |
| D4a, D4b (P2) | Số hiển thị < số in thật | Hiển thị số in thật (có thể vượt mục tiêu); đọc 141D lần cuối khi máy ngừng in; ghi "in thừa / còn thiếu" khi kết thúc lượt | `AppController.cpp` (`FinishJob`) |
| D5 (P2) | Không lưu tiến độ khi đang in; ghi đè trực tiếp | Lưu mỗi 2 s khi số đổi; ghi `.tmp` rồi `MoveFileEx` thay thế | `AppController.cpp`, `PrintPersistStorage.cpp` |
| T1 (P2) | Bấm DỪNG lúc đang bắt đầu in vẫn gửi Start Print | Kiểm tra lệnh khẩn đang chờ (`RequestQueue::UrgentPending`) giữa các bước → huỷ lệnh IN | `AppController.cpp/.h`, `RequestQueue.h` |
| E1 (P2) | Lỗi nặng tắt đột ngột, không có dump | `crash::Install()`: ghi `logs\crash_*.dmp` + `.txt` | `common/CrashHandler.h/.cpp`, `main.cpp`, `.vcxproj`, `build_release.bat` |
| D6a (P3, sửa kèm) | Bấm DỪNG khi chưa kết nối ghi "đã gửi" | Báo lỗi "Chưa kết nối máy in" | `AppController.cpp` |

**Thay đổi hành vi**
- Máy đang in nhưng không do lệnh IN của phần mềm → chỉ cảnh báo 1 lần, không tự dừng theo số lượng.
- Số "đã in" hiển thị có thể lớn hơn mục tiêu (đúng bằng số máy đã in).
- Ngắt kết nối khi đang in → phần mềm thôi theo dõi lượt in (có cảnh báo, đã lưu tiến độ).

**Test**
- Mới: `tests/RiskTests.cpp` (19 kịch bản chèn lỗi; trả mã 1 nếu mục đã sửa bị tái hiện), `tests/CrashTests.cpp` (6 kiểm tra), `tests/LinxSim.h` (máy in giả tách từ `ManualFlowTests.cpp`), `tests/build_risk_tests.bat`; `build_tests.bat` chạy thêm CrashTests + RiskTests; `RciSimTests` cập nhật ca "sai mã lệnh".
- Kết quả: RciFrameTests 58, LogTests 34, RciTraceTests 25, CrashTests 6, LicenseTests 47, UiTests 10473, AuthTests 550, RciSimTests 58, AppControllerTests 24 — **0 lỗi**; ManualFlowTests 43 ca — 0 FAIL; RiskTests — **0 mục P1/P2 bị tái hiện**. Build Release OK, chạy/tắt exe bình thường.
- Còn lại (P3, chưa sửa): T1L (2,3 s), T2 (3,86 s), T3 (3,2 s), D7, E2, D5b; D6c còn thừa ~7 bản ở 10 bản/s do chờ ACK 0,7 s. Chi tiết: `tests/RISK_ASSESSMENT.md` mục "Kết quả sau khi sửa".

---

## Phiên 9 — 2026-12-06 — Đánh giá rủi ro (không đổi code chương trình)

**Yêu cầu:** đánh giá luồng hệ thống, rủi ro hỏng dữ liệu / trễ timing, xử lý ngoại lệ; kiểm tra bằng test và đưa ra thang mức độ nghiêm trọng.

**Kết quả:** `tests/RiskTests.cpp` + `tests/RISK_ASSESSMENT.md`: thang S1–S4 (ảnh hưởng), L (khả năng xảy ra), P1–P3 (ưu tiên). Tìm thấy 3 mục S1 (D3a, D3b, D2), 4 mục S2 cần sửa ngay (D6b, D6c, D1, D1c), 4 mục S2 sửa trong đợt (D4a, D4b, D5, E1), 6 mục S3, 2 kịch bản không tái hiện (D1b, T4).

---

## Phiên 8 — 2026-12-04 — R55: Debug gửi/nhận RCI

**Yêu cầu:** chức năng debug trong Cài đặt để kiểm tra dữ liệu gửi/nhận: nút ON/OFF, lưu/đọc lại dữ liệu (polling chỉ ghi khi thay đổi), bật thì hiện cửa sổ hiển thị gửi/nhận.

**Thay đổi:** thẻ **Debug** trong ⚙ Cài đặt (Giám sát viên bật/tắt), cửa sổ "Debug RCI" (TX/RX hex, tên lệnh, ACK/NAK, P/C-STATUS, thời gian phản hồi), lưu `logs\rci_trace_YYYY-MM-DD.csv`. File: `debug/RciTrace.*`, `ui/dialogs/RciDebugWindow.*`, `RciClient.*`, `SettingsDialog.*`, `WindowManager.*`; `.gitignore` thêm ngoại lệ cho thư mục `debug/`; `REAL_PRINTER_TESTS` thêm RT-H04.

**Test:** `tests/RciTraceTests.cpp` 25 kiểm tra — 0 lỗi; các bộ test cũ không đổi kết quả.

---

## Phiên 7 — 2026-11-23 → 24 — R46–R54

Mật khẩu viết cứng, sau đó đơn giản hoá: Vận hành viên là cấp thấp nhất không mật khẩu, Giám sát 1234 tự hạ cấp sau 24 giờ (R46, R51); tự đọc kích thước field + bản tin sau khi kết nối, gửi nội dung bằng 158D theo tên (R47); Vận hành viên xem Cài đặt chỉ đọc (R48); tổ chức lại mã nguồn `include/` + `src/` theo thư mục chức năng (R49); công cụ cấp mã `LicenseKeygenGui` (R50); rút gọn nhật ký sự kiện (R52); dọn bố cục Cài đặt (R53); hỏi số đếm mỗi 100 ms khi gần đủ sản lượng để giảm in thừa (R54). Commit `62d8bf8`, `5fcbd89` (2026-11-24).

## Phiên 6 — 2026-11-23 — R44–R45

Chọn bản tin từ danh sách trên máy (97D/30D/157D/141D); phân quyền 2 mức có mật khẩu (sau này được thay bằng R46/R51).

## Phiên 5 — 2026-11-22 — R43

Cửa sổ co giãn (bố cục trong `UILayout.h`), gộp các chức năng phụ vào ⚙ Cài đặt.

## Phiên 4 — 2026-11-22 — R41–R42

Nhật ký theo ngày trong `%LOCALAPPDATA%\LinxController\logs` (tự dọn 90 ngày / 200 MB), nhật ký sự kiện CSV; giới hạn 6000 giờ chạy + mã gia hạn ECDSA P-256 gắn mã máy tính và serial máy in. Commit `cb01307`.

## Phiên 3 — 2026-11-18 — R33–R40 (theo kết quả thử máy in thật)

Dữ liệu gửi đúng bằng kích thước remote field (157D); điều kiện bắt đầu in (mực/dung môi, lỗi, jet); hiển thị cảnh báo máy; nút "Tải Về"; in bù/trừ; tự dừng khi đủ sản lượng, số đã in = đếm hiện tại − mốc (đến R56 đổi sang đếm theo phần tăng).

## Phiên 2 — 2026-11-16 — R18–R32

Độ tin cậy luồng worker: trạng thái `valid`, mất kết nối sau 5 lần lỗi, `PrinterState` chỉ ghi trong worker, bỏ `sleep_for`, lệnh khẩn chen đầu hàng đợi (`PushFront`), Logger UTF-8, test `AppControllerTests` + `FakePrinter`, `ManualFlowTests` (24 ca theo manual), đóng gói `build_release.bat`.

## Phiên 1 — 2026-11-13 — R01–R17

Cổng RCI 29043; kiểm tra ACK + Command ID cho mọi lệnh ghi; bảng P-STATUS/C-STATUS theo manual; tìm `ESC ETX` đúng cặp; quy trình in (jet → 30D → 29D → Start Print); 158D đọc độ dài bằng 157D; UTF-8; dọn worker thread; giới hạn số lượng 1..999.999.999; unit test khung truyền (`RciFrameTests`) và test với máy in giả TCP (`RciSimTests`). Mã nguồn được commit lần đầu `3a62504` (2026-11-20).
