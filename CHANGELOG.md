# Nhật ký sửa đổi (CHANGELOG)

Mỗi thay đổi có mã `Rnn` và ngày sửa. Trong code, tìm theo chuỗi `[2026-11-13 Rnn]` để truy vết.
Tài liệu tham chiếu: *Linx RCI Reference Manual MP65969-7* (CJ400 / 8800 / 8900 / Linx 10).

## 2026-12-14 — lô 15: bản quyền 2000 giờ, mã gia hạn đặt lại

| Mã | Nội dung | File chính |
|---|---|---|
| R63 | Hạn mức mặc định `kBaseHours` 500 → **2000 giờ** chương trình chạy (vẫn chỉ đếm khi phần mềm chạy). Chỉ áp dụng cho **máy cài mới**; máy đã cài giữ hạn mức đã lưu trong `license.dat`/registry. Mã gia hạn **đặt lại** thay vì cộng dồn: bộ đếm về 0, hạn mức = số giờ của mã (giờ còn dư bị bỏ). Hợp nhất 2 nơi lưu: nếu khác số mã đã dùng thì lấy bản có nhiều mã hơn (bản sau gia hạn). Thông báo "Đã đặt lại thời hạn sử dụng: N giờ kể từ bây giờ". `LicenseTests` 56 kiểm tra. Công cụ cấp mã: `LicenseKeygenGui` mặc định 2000 giờ, nhãn "Số giờ (đặt lại thời hạn)"; `LicenseKeygen.exe` bấm đúp thì hiện hướng dẫn và chờ Enter (trước đây chớp rồi tắt); nhúng manifest vào exe (không cần file `.manifest` đi kèm) | `license/LicenseCore.h/.cpp`, `ui/dialogs/SettingsDialog.cpp`, `tests/LicenseTests.cpp`, `tools/LicenseKeygen*.cpp`, `tools/build_keygen.bat` |

## 2026-12-14 — lô 14: bản tin nhiều remote field (tối đa 4)

| Mã | Nội dung | File chính |
|---|---|---|
| R62 | Trước đây chỉ dùng trường ĐẦU TIÊN của bản tin (một ô nhập, tên mặc định cứng `RemoteField1`). Nay vùng "Dữ liệu in" có **1–4 dòng**, mỗi remote field của bản tin hiện hành (157D, đúng thứ tự máy trả) một dòng: nhãn `tên (số ký tự)`, ô nhập giới hạn đúng số ký tự, bộ đếm `6/20`; đổi bản tin → dựng lại các dòng (3–4 dòng thì các hàng dưới dịch xuống, ô nhật ký co lại; 1–2 dòng giữ nguyên bố cục). Giá trị nhớ theo từng bản tin trong phiên; bản tin mới → ô trống. Nút IN / Upload gửi **mọi trường trong MỘT lệnh 158D** (n cặp tên/giá trị); **trường trống = khoảng trắng** đủ độ dài; trường quá dài → báo tên trường, không gửi. Bản tin > 4 trường → chặn IN/Upload. Bản tin không có trường → vẫn in (không gửi 158D); có dữ liệu mà bản tin không có trường → huỷ. Chưa đọc được danh sách trường → chặn, yêu cầu chọn lại bản tin / Dowload. Nội dung lượt in = giá trị các trường nối bằng 0x1F (nội dung cũ một chuỗi = trường 1, file lưu cũ vẫn dùng được); in tiếp khi mọi trường giống (bỏ khoảng trắng đệm). Log chọn bản tin liệt kê các trường. Test mới `RemoteFieldsTests` (70 kiểm tra: tiện ích, bố cục 1–4 dòng, M1–M11); `LinxSim` hỗ trợ bản tin nhiều field + 158D nhiều cặp (sai một cặp → NAK 23, không đổi gì); TC-PRD-07 theo hành vi mới | `common/RemoteFields.h` (mới), `common/CommonTypes.h`, `common/CommonDefs.h`, `rci/RciClient.cpp/.h`, `controller/AppController.cpp/.h`, `ui/UILayout.h`, `ui/UIManager.cpp/.h`, `ui/WindowManager.cpp`, `tests/RemoteFieldsTests.cpp`, `tests/LinxSim.h`, `tests/ManualFlowTests.cpp`, `tests/build_tests.bat` |

## 2026-12-14 — lô 13: in bù, màu cảnh báo, nhật ký vận hành (sau chạy thử máy thật 14/12)

| Mã | Nội dung | File chính |
|---|---|---|
| R61 | **In bù sau khi đủ sản lượng**: trước đây bấm IN bị báo "SET lại số lượng", SET thì số đã in về 0. Nay in bù (mục tiêu > số đã in) coi như đã xác nhận số lượng → bấm IN là **in tiếp** từ số đã in (`▶️ In tiếp: đã in 20/25`), không gửi 140D; log gợi ý "bấm IN để in tiếp N bản". Nút điều chỉnh mở cả khi jet tắt (Idle) - bấm IN tự bật jet. **Màu**: cảnh báo = chữ vàng đậm (in đậm), lỗi = đỏ, theo biểu tượng đầu dòng (⚠️ / ❌ ⛔ 🔴); ô Cảnh báo đổi sang RichEdit, dòng "LỖI: …" đỏ, "Cảnh báo: …" vàng đậm. **Nhật ký**: thông tin kỹ thuật (log của RciClient, C-STATUS, mã P-STATUS, mask, gửi lại lệnh dừng, 174D, serial, lỗi nội bộ worker) gắn cờ `kLogTech` - chỉ hiện khi bật Debug RCI (từ dòng mới), file sự kiện vẫn ghi cảnh báo/lỗi kỹ thuật với tiền tố `[KT]`. Đổi lời các câu vận hành: "🔴 Lỗi máy in: …", "✅ Máy in đã hết lỗi", "❌ Máy không nhận bản tin … tên bản tin không có dấu", bỏ mã lệnh (0x8C, 0x9E, 30D, 158D) khỏi câu vận hành. Test: `FluidPrintTests` B1/B2 (in bù khi jet chạy / jet tắt) + kiểm tra mức/lọc nhật ký; TC-MSG-04 theo câu mới; RiskTests đếm mức bỏ cờ kỹ thuật | `controller/MessageDef.h`, `controller/AppController.cpp`, `ui/UIManager.cpp/.h`, `ui/MessageLogger.cpp`, `ui/WindowManager.cpp`, `tests/FluidPrintTests.cpp`, `tests/ManualFlowTests.cpp`, `tests/RiskTests.cpp` |

## 2026-12-13 — lô 12: mực / dung môi / hộp mực và điều kiện khởi động jet (theo MP65969-7 + máy thật)

| Mã | Nội dung | File chính |
|---|---|---|
| R60 | Máy thật 12/12 báo trên màn hình "không tìm thấy hộp mực / hộp dung môi" nhưng lệnh 14H chỉ có bit 6 (Scheduled Maintenance) → phần mềm không biết. Theo tài liệu, các cảnh báo này nằm ở **174D Enhanced Error Request** (Table 2-12). **Hỏi 174D** mỗi 5 s (1 s khi đang khởi động jet, bỏ qua khi gần đủ sản lượng), hiện trên UI + log Warning ON/OFF; máy không hỗ trợ (NAK 17) hoặc 3 lần không trả lời → thôi hỏi trong lần kết nối. **Trước khi gửi Start Jet** (nút Bật jet và nút IN khi jet tắt): đọc 14H + 174D; **không gửi lệnh, báo rõ lý do** khi: bit 3/4 (Ink/Solvent Low — 8900: Cartridge Empty; tài liệu: máy không khởi động jet), P-STATUS ≠ 0, jet Fault, **174D mask 1 bit 24–29** (không tìm thấy / không hợp lệ / hết hạn hộp mực-dung môi) hoặc **mask 2 bit 0–1** (sai loại mực / dung môi) — theo xác nhận của người dùng máy không khởi động jet với các cảnh báo này. Jet đang chạy → không gửi lệnh thừa (trước đây máy NAK 19). Máy **NAK** Start Jet → báo lý do tiếng Việt (47 Ink low, 48 Solvent low, 49 Print fail, 51 Phase, 52 TOF). Máy **ACK rồi huỷ khởi động** (tài liệu: kiểm tra mức sau khi ACK) → nhận ra ngay qua bit 3/4 hoặc 174D, báo "⛔ Máy huỷ khởi động jet" thay vì treo "Đang khởi động Jet..." tới hết 10 phút. Tên bit 3/4 ghi rõ nghĩa trên 8800/8900. Test mới `tests/FluidTests.cpp` (28 kiểm tra, F1–F11); `LinxSim` thêm 174D, Start Jet khi mực thấp / thiếu hộp; ManualFlowTests TC-SEQ-03 (không gửi 0F khi jet đang chạy), TC-FRM-03 (+174D) | `rci/RciClient.cpp/.h`, `rci/RciWarnings.cpp/.h`, `controller/AppController.cpp/.h`, `debug/RciTrace.cpp/.h`, `tests/FluidTests.cpp`, `tests/LinxSim.h`, `tests/ManualFlowTests.cpp`, `tests/build_tests.bat`, `GHI_CHU_DU_LIEU_RCI.md` |

## 2026-12-12 — lô 11: sửa theo dữ liệu máy in thật (trace 07/12, 12/12)

| Mã | Nội dung | File chính |
|---|---|---|
| R59 | **141D (bộ đếm)**: máy thật chỉ trả 4 byte bộ đếm, không có tên bản tin → trước đây luôn bị coi là lỗi, **chặn nút IN** (không có lần nào gửi được 11H). Nay nhận dữ liệu ≥ 4 byte, tên có thể rỗng; tên bản tin lấy từ bản tin vừa tải (30D); in tiếp so theo nội dung + bản tin đã tải. Đổi bản tin trên máy (không còn so tên được): bộ đếm nhảy/giảm bất thường được lần đọc sau xác nhận → không cộng, lấy mốc mới, dừng in (`⛔ Bộ đếm máy thay đổi bất thường`). Tải về / chọn bản tin không xoá tên bản tin đang biết, không còn cảnh báo sai "bản tin hiện hành khác". **97D (danh sách bản tin)**: định dạng thật `'M' + số bản tin 2 byte + n × 41` (3 / 44 / 946 byte) → trước đây không đọc được; thời gian chờ 3000 → 1000 ms (máy trả trong 5–323 ms). **Kết nối**: chỉ coi là đã kết nối khi `14H` trả lời hợp lệ (thử 2 lần) — thiết bị nhận TCP nhưng không trả lời RCI (vd nhập nhầm 192.168.0.1) trước đây vẫn chạy 152D/97D/157D (treo ~8,5 s) và tự kết nối lại vô hạn; nay báo rõ, tối đa 1 lần thử lại. **Chờ jet chuyển trạng thái** 5 → 10 phút (jet thật khởi động 4,5–5,3 phút). Test: `LinxSim` dùng định dạng thật (tuỳ chọn `countReplyHasName` cho kiểu tài liệu); `Msg97DTests` thành test hồi quy với khung hex thật (`tests/RealTraceFrames.h`, 72 kiểm tra); RiskTests thêm D3c; TC-MSG-01 không còn tự chọn bản tin (máy không báo bản tin hiện hành). **Chưa kiểm chứng trên máy thật**: hướng đếm của bộ đếm khi in, tự dừng khi đủ | `rci/RciClient.cpp`, `controller/AppController.cpp`, `tests/LinxSim.h`, `tests/Msg97DTests.cpp`, `tests/RealTraceFrames.h`, `tests/RiskTests.cpp`, `tests/ManualFlowTests.cpp`, `tests/build_tests.bat`, `GHI_CHU_DU_LIEU_RCI.md` |

## 2026-12-06 — lô 10: sửa "Tự cuộn xuống" trong cửa sổ Debug

| Mã | Nội dung | File chính |
|---|---|---|
| R58 | Cửa sổ Debug RCI: "Tự cuộn xuống" không có tác dụng — lệnh cuộn (`EM_SCROLLCARET`) được gửi khi ô văn bản đang tắt vẽ lại (`WM_SETREDRAW FALSE`) và phụ thuộc con trỏ soạn thảo (ô không có focus). Sửa: bật vẽ lại trước, rồi cuộn bằng `WM_VSCROLL SB_BOTTOM`; khi tắt tự cuộn vẫn giữ nguyên vị trí đang đọc và vùng bôi đen. Test mới `tests/DebugWindowTests.cpp` (11 kiểm tra: bật / có focus / tắt giữ vị trí / bật lại), thêm vào `build_tests.bat` | `ui/dialogs/RciDebugWindow.cpp`, `tests/DebugWindowTests.cpp`, `tests/build_tests.bat` |

## 2026-12-06 — lô 9: lượt in bền vững, tạm dừng / in tiếp (sửa N1 N2 N4 N5 N6 sau tái đánh giá)

| Mã | Nội dung | File chính |
|---|---|---|
| R57 | **Lượt in không còn bị đóng** khi máy ngừng in, khi ngắt kết nối hay khi tắt/mở lại phần mềm; chỉ SET (lô mới) hoặc bấm IN với nội dung/bản tin khác mới bắt đầu lượt mới. Máy in lại từ bảng điều khiển sau lỗi → vẫn đếm tiếp và tự dừng khi đủ (N1); ngắt rồi kết nối lại → đếm tiếp, kể cả bản in trong lúc ngắt (N4). Lưu lượt in vào `last_print_data.json` (`jobActive`, `jobContent`, `jobMessage`, `machineCount`) → mở lại phần mềm giữa ca (kể cả sau khi sập) vẫn đếm đúng và tự dừng. **Tạm dừng / in tiếp**: bấm DỪNG rồi bấm IN với cùng nội dung → đếm tiếp từ số đã in, chỉ in phần còn thiếu (N6). **Start Print không trả lời**: lượt in được bật trước khi gửi lệnh; không có ACK thì hỏi trạng thái, máy đang in vẫn theo dõi và tự dừng (N2). **Bộ đếm bất thường** (giảm, hoặc tăng nhanh hơn 20 + 100 bản/s) phải được lần đọc kế tiếp xác nhận mới dùng (N5). Đổi bản tin trên máy: tạm ngừng đếm (không đóng lượt), quay lại bản tin cũ thì đếm tiếp. SET không còn giả định 140D đặt bộ đếm máy = số SET (lấy mốc ở lần đọc sau). `SavePrintDataOnExit` bỏ qua khi luồng UI gọi lúc worker đang chạy (tránh tranh chấp dữ liệu); SET tự lưu trên worker. Test: RiskTests thêm N1–N6, N4b (sập rồi mở lại), chèn lỗi "8DH báo 0" | `AppController.cpp/.h`, `PrintPersistData.h`, `PrintPersistStorage.cpp`, `WindowManager.cpp`, `tests/RiskTests.cpp` |

## 2026-12-06 — lô 8: sửa rủi ro P1/P2 (sản lượng, lệnh dừng, trả lời trễ, lưu tiến độ, bắt lỗi nặng)

| Mã | Nội dung | File chính |
|---|---|---|
| R56 | Sửa các mục P1/P2 trong `tests/RISK_ASSESSMENT.md`. **Đếm sản lượng theo phần tăng** của bộ đếm 141D (không còn "đếm hiện tại − mốc"): bộ đếm giảm/reset → cảnh báo và cộng tiếp (D3a); máy đổi sang bản tin khác → cảnh báo + dừng in, không báo "đã đạt" (D3b); không đọc được mốc lúc bắt đầu (thử lại 1 lần) → huỷ in (D2); máy in mà không do phần mềm bắt đầu → chỉ cảnh báo, không tự dừng. **Lệnh dừng tin cậy**: chờ ACK 0,7 s, kiểm tra trạng thái, gửi lại tối đa 3 lần, hết lần thì báo "HÃY DỪNG IN TRÊN MÁY" (D6b, D6c); bấm DỪNG khi chưa kết nối → báo lỗi thay vì "đã gửi" (D6a). **Bỏ trả lời muộn**: `RciClient` xả dữ liệu còn trong socket trước khi gửi và bỏ khung có mã lệnh khác lệnh đang chờ → hết lệch cặp gửi/nhận và mất kết nối giả (D1, D1c). Số hiển thị = số in thật (có thể vượt mục tiêu), ghi "in thừa/còn thiếu" khi kết thúc lượt; đọc số đếm lần cuối khi máy ngừng in (D4a, D4b). Lưu tiến độ mỗi 2 s khi đang in, ghi file tạm rồi thay thế (D5). Bấm DỪNG trong lúc đang bắt đầu in → huỷ, không gửi Start Print (T1). Bắt lỗi nặng: ghi `logs\crash_*.dmp` + `.txt` (E1). Test mới: `RiskTests` (tái hiện rủi ro, trả 1 nếu mục đã sửa bị tái hiện), `CrashTests` (6 kiểm tra); `LinxSim` tách ra `tests/LinxSim.h` | `AppController.cpp/.h`, `RequestQueue.h`, `RciClient.cpp/.h`, `PrintPersistStorage.cpp`, `common/CrashHandler.h/.cpp`, `main.cpp`, `.vcxproj`, `build_release.bat`, `tests/RiskTests.cpp`, `tests/CrashTests.cpp`, `tests/LinxSim.h`, `tests/build_tests.bat`, `tests/build_risk_tests.bat`, `tests/RciSimTests.cpp` |

## 2026-11-23 — lô 7: mật khẩu cố định, sửa nạp kích thước field / in nhiều field

| Mã | Nội dung | File chính |
|---|---|---|
| R46 | Đơn giản hóa phân quyền: mật khẩu viết cứng (Vận hành 1111, Giám sát 1234), bỏ đổi mật khẩu / băm / mục `pin*` trong settings; Vận hành không hết hạn; Giám sát tự đăng xuất đúng 24 giờ kể từ lúc đăng nhập; thẻ "Bảo mật" → "Tài khoản" | `AuthCore.*`, `SettingsDialog.*`, `AppSettings.*`, `WindowManager.*` |
| R47 | Sau khi kết nối tự đọc kích thước field + bản tin hiện hành (157D/141D), không cần bấm Tải Về. Bắt đầu in gửi nội dung bằng 158D theo tên thay cho 29D: 158D chỉ ghi đúng field đã chọn, an toàn cả khi bản tin có nhiều field (29D đòi tổng ký tự mọi field) | `AppController.cpp` |
| R48 | Vận hành viên mở được ⚙ Cài đặt ở chế độ chỉ xem (vô hiệu IP, tự kết nối lại, tên bản tin, giữ nhật ký, mã gia hạn, Lưu, Kích hoạt; còn Đổi người dùng / xem nhật ký / sao chép thông tin / Đóng). XÓA NHẬT KÝ vẫn chỉ cho Giám sát | `SettingsDialog.*`, `WindowManager.cpp` |
| R49 | Tổ chức lại mã nguồn: header trong `include/`, source trong `src/`, mỗi nơi chia thư mục con theo chức năng (`rci/`, `controller/`, `ui/`, `ui/dialogs/`, `auth/`, `license/`, `logging/`, `settings/`, `common/`, `third_party/`); `#include` tính từ `include/`; nhóm trong `.vcxproj.filters` khớp cây thư mục; cập nhật `.vcxproj`, `build_release.bat`, `build_tests.bat`; không đổi logic | toàn bộ |
| R50 | Công cụ cấp mã dạng cửa sổ `LicenseKeygenGui` (bản dòng lệnh `LicenseKeygen.exe` là chương trình console nên bấm đúp chỉ chớp rồi tắt): dán thông tin khách → tự tách mã máy/serial, seq tự tăng, tự kiểm tra bằng khóa công khai của phần mềm, sao chép vào clipboard, ghi `issued_codes.csv`; thêm `tools\build_keygen.bat` | `tools/LicenseKeygenGui.cpp` |
| R51 | Vận hành viên là cấp thấp nhất, KHÔNG mật khẩu, là cấp mặc định khi mở phần mềm (bỏ màn hình đăng nhập lúc khởi động); chỉ Giám sát viên có mật khẩu (1234), tự hạ về Vận hành khi đủ 24 giờ; "Đổi người dùng" = đăng nhập Giám sát (từ Vận hành) hoặc về Vận hành (từ Giám sát, không mật khẩu) | `AuthCore.*`, `WindowManager.*`, `SettingsDialog.cpp`, `main.cpp` |
| R52 | Rút gọn nhật ký, chỉ giữ thông báo quan trọng: file sự kiện `events_*.csv` chỉ lưu mức cảnh báo / lỗi / sự kiện chính (kết nối, bắt đầu in, đủ sản lượng, dừng in, đổi bản tin, SET / in bù-trừ, cảnh báo máy bật-tắt, gia hạn); thông tin thường và gỡ lỗi chỉ hiện trên màn hình. File kỹ thuật `linx_*.log` chỉ ghi cảnh báo + lỗi. Bỏ cài đặt "dung lượng tối đa" (cố định 200 MB), còn "số ngày giữ" | `EventLog.h`, `Logger.h`, `AppController.cpp`, `SettingsDialog.cpp`, `AppSettings.*` |
| R53 | Cài đặt: bỏ hẳn các đoạn văn bản hướng dẫn trong 4 thẻ (đã bị chú thích) và căn lại vị trí: thẻ Kết nối / Bản quyền dồn lên, thu nhỏ khung thẻ và cửa sổ (445 → 395) cho vừa nội dung | `SettingsDialog.cpp` |
| R54 | Giảm in thừa ở tốc độ cao: khi GẦN ĐỦ sản lượng (còn ≤ max(5, tốc độ in × 1,5 s) bản; tốc độ ước lượng từ các lần đếm) hỏi print count mỗi 100 ms thay vì ~300–450 ms (status vẫn 300 ms); vòng worker không còn chặn thêm 50 ms mỗi lượt. Đo bằng máy giả: ~3 → ~8 lần hỏi/giây, trễ từ bản in cuối tới lệnh dừng ≈ 60–110 ms. TC-CON-04 sửa theo `MAX_RECONNECT_ATTEMPTS = 1` | `AppController.cpp/.h` |
| R55 | Debug gửi/nhận RCI: ⚙ Cài đặt › thẻ **Debug** với nút ON/OFF (Giám sát viên), "Xem dữ liệu đã lưu...", "Mở thư mục". Bật thì hiện cửa sổ "Debug RCI" hiển thị trực tiếp từng khung TX/RX (hex, tên lệnh, ACK/NAK, P/C-STATUS, mã lỗi, thời gian phản hồi ms); polling 14H/8DH chỉ ghi khi dữ liệu đổi (ghi số lần bỏ qua). Lưu `logs\rci_trace_YYYY-MM-DD.csv`, xóa theo số ngày giữ nhật ký. `RciClient::SendFrame` bọc `SendFrameImpl` để ghi; test `RciTraceTests` (25 kiểm tra) | `debug/RciTrace.h/.cpp`, `ui/dialogs/RciDebugWindow.h/.cpp`, `RciClient.cpp/.h`, `SettingsDialog.cpp/.h`, `WindowManager.cpp/.h`, `.vcxproj`, `build_release.bat`, `tests/build_tests.bat`, `tests/RciTraceTests.cpp` |

Test mới: `AuthTests` (550), TC-FLD-01..04 (LinxSim có 4 field 10/5/8/3 và 4 bản tin), TC-PRD-03 đổi sang 9DH/9EH. Mô phỏng Python: 4 bản tin MSG1..MSG4, mỗi bản tin 1 field (RemoteField1..4 dài 10/5/8/3), 157D trả field của bản tin đang tải (138 kiểm tra). **Chưa thử với máy in thật.**

## 2026-11-23 — lô 6: chọn bản tin từ danh sách, phân quyền 2 mức

| Mã | Nội dung | File chính |
|---|---|---|
| R44 | Ô chọn bản tin (97D `M` → danh sách; 30D khi chọn; 157D + 141D để cập nhật kích thước field); đọc danh sách tự động sau khi kết nối; khóa khi đang in (máy NAK 20); bản tin bị xóa → tự làm mới; bố cục thêm một hàng (`UILayout.h`, tối thiểu 520×590) | `RciClient.*`, `AppController.*`, `UIManager.*`, `UILayout.h`, `WindowManager.cpp` |
| R45 | Phân quyền 2 cấp, MỖI CẤP có mật khẩu (Vận hành mặc định 1111, Giám sát mặc định 1234; băm PBKDF2-SHA256; không giới hạn lần sai; không có quên mật khẩu); đăng nhập bắt buộc khi mở phần mềm; phiên Giám sát tự hết sau 24 giờ (chỉnh được); cấp người dùng chỉ hiện trong ⚙ Cài đặt › Bảo mật (không có nút vai trò ở màn hình chính, không ghi cấp vào ô nhật ký); ⚙ Cài đặt và XÓA NHẬT KÝ chỉ cho Giám sát. Bỏ phần vết kiểm toán theo yêu cầu | `AuthCore.*`, `PinDialog.*`, `SettingsDialog.*`, `AppSettings.*`, `WindowManager.cpp`, `main.cpp` |

Test mới: `AuthTests` (248), `UiTests` mở rộng (11203), TC-MSG-01..05 (đổi tên TC-MSG cũ đã bị gỡ ở R39). Sửa lỗi test cũ: cổng giấy phép trong TC-LIC bắt biến cục bộ đã hết phạm vi. **Chưa thử với máy in thật** (bố cục trả về của 97D suy ra từ manual: đọc linh hoạt đếm 1/2 byte).

## 2026-11-22 — lô 5: giao diện co giãn, gộp chức năng vào ⚙ Cài đặt

| Mã | Nội dung | File chính |
|---|---|---|
| R43 | Cửa sổ co giãn (viền kéo, phóng to, tối thiểu 520×560; bố cục tính trong `UILayout.h`, ô nhật ký chiếm phần chiều cao còn lại); hỗ trợ DPI cao (per-monitor v2, `WM_DPICHANGED`); nhớ vị trí/kích thước. Gộp Xem nhật ký / Gia hạn / Kết nối vào một biểu tượng ⚙ → cửa sổ Cài đặt có thẻ (`SettingsDialog`). Cài đặt lưu `settings.json` (`AppSettings`): IP mặc định, tự kết nối lại (`AppController::SetAutoReconnectAllowed`), tên bản tin khi in (trước đây chưa có ô nhập), thời gian giữ nhật ký (`Logger::SetRetention`) | `UILayout.h`, `AppSettings.*`, `SettingsDialog.*`, `UIManager.*`, `WindowManager.*`, `FontManager.h`, `main.cpp` |

Test mới: `UiTests` (8456 kiểm tra: bố cục ở 4 mức DPI × 6 kích thước không tràn / không chồng; co giãn đúng; cài đặt đọc/ghi/làm sạch; kẹp cửa sổ vào màn hình), TC-SET-01. Đã chụp ảnh màn hình thật để kiểm tra (mặc định, phóng to, các thẻ Cài đặt).

## 2026-11-22 — lô 4: lưu nhật ký, giới hạn thời gian sử dụng

| Mã | Nội dung | File chính |
|---|---|---|
| R41 | Nhật ký: file theo ngày trong `%LOCALAPPDATA%\LinxController\logs`, tự dọn (90 ngày / 200 MB); nhật ký sự kiện `events_YYYY-MM.csv`; nút "Xem nhật ký" (lọc tháng/ngày/mức độ/từ khoá, xuất CSV, mở thư mục) | `Logger.h`, `EventLog.h`, `AppPaths.h`, `LogViewerDialog.*`, `UIManager.cpp` |
| R42 | Giới hạn 6000 giờ chạy + mã gia hạn ECDSA P-256 gắn mã máy tính và serial máy in (lệnh 152D); đếm giờ lưu 2 nơi có HMAC; hết hạn thì khoá điều khiển in (`AppController::SetLicenseGate`); cửa sổ "Gia hạn"; công cụ `tools/LicenseKeygen.cpp` | `LicenseCore.*`, `LicenseDialog.*`, `LicensePublicKey.h`, `RciClient.*`, `AppController.*`, `WindowManager.cpp` |

Test mới: `LogTests` (33), `LicenseTests` (47), TC-LIC-01..04. Bộ test ghi vào `%TEMP%`, không đụng nhật ký / giấy phép thật. **Chưa thử với máy in thật** (lệnh 152D chỉ kiểm chứng với máy in giả theo manual 2.2.45).

## 2026-11-18 — lô sửa 3 (kết quả thử máy in thật)

| Mã | Nội dung | File chính |
|---|---|---|
| R33 | Dữ liệu gửi xuống LUÔN đúng bằng kích thước remote field: đọc 157D, từ chối nếu dài hơn, đệm khoảng trắng nếu ngắn hơn (cả đường 29D khi in lẫn 158D khi tải lên). Không đọc được 157D thì huỷ thay vì gửi sai độ dài. UI giới hạn ô nhập theo kích thước field | `AppController.cpp`, `UIManager.cpp` |
| R34 | Điều kiện bắt đầu in: chặn khi hết mực/dung môi (P-STATUS 7/10), còn lỗi P-STATUS chưa xoá, jet fault, hoặc warning nghiêm trọng (cover off, dữ liệu hỏng, chưa có message) | `RciWarnings.cpp`, `AppController.cpp` |
| R35 | Cảnh báo/lỗi của máy hiển thị trên phần mềm (ô "CẢNH BÁO MÁY IN"), kể cả bit warning chưa đặt tên | `RciWarnings.cpp`, `UIManager.cpp`, `CommonTypes.h` |
| R36 | Nút "Tải Về": đọc tên + kích thước remote field (157D), tên message + print count (141D) về phần mềm để sửa nội dung/số lượng rồi tải lại. RCI không có lệnh đọc GIÁ TRỊ hiện tại của field nên nội dung lấy từ bản lưu cục bộ | `AppController.cpp`, `WindowManager.cpp` |
| R37 | In bù/trừ khi máy đang chạy ("Bù/Trừ (+/-)" + "Điều chỉnh"): đổi mục tiêu ở phần mềm, không đụng count trên máy, không gián đoạn lệnh in; từ chối nếu mục tiêu mới < số đã in | `AppController.cpp`, `PrinterModel.h` |
| R38 | Đủ sản lượng thì tự gửi Stop Print (1 lần). Số đã in = count hiện tại - count lúc bắt đầu in (sửa luôn TC-PRD-04/05) | `AppController.cpp` |

Kiểm chứng 2026-11-18 (bản debug, không ASan): `RciFrameTests` 58/58, `RciSimTests` 50/50, `AppControllerTests` 24/24, `ManualFlowTests` 28 test case 0 FAIL (thêm TC-NEW-01..04; sửa race trong TC-CON-01). **Chưa thử với máy in thật.**
R40 (2026-11-18): `RciClient::SendFrame` không còn cắt bộ đệm 8192 byte khi reply hợp lệ lớn (chỉ cắt khi không thấy header ESC ACK/NAK). Cổng test đổi được bằng `set TEST_PORT=...`. (Tính năng "sửa bản tin trực tiếp" 26D/25D đã thử rồi HỦY theo yêu cầu; dùng phương án đọc kích thước field bằng 157D ở R36.)

Chưa làm: mục 3 (ý nghĩa count "số lần hoàn thành 1 lần in") — theo yêu cầu bỏ qua.

## 2026-11-16 (lô sửa 2
, ~18:00–18:40 +07:00) — luồng xử lý, quản lý thread, đóng gói

| Mã | Nội dung | File chính |
|---|---|---|
| R18 | `PrinterStatus.valid`: status timeout/NAK/sai khung không còn bị dùng như dữ liệu thật; 5 lần lỗi liên tiếp -> coi như mất kết nối | `RciClient.*`, `AppController.cpp` |
| R19 | `GetCurrentJobContent()` trả bản sao dưới mutex (hết data race UI/worker) | `PrinterModel.h` |
| R20 | `PrinterState` chỉ được GHI trong worker; `Connect()` phía UI chỉ đẩy request; bỏ qua yêu cầu Connect trùng | `AppController.cpp` |
| R21 | Watchdog 5 phút cho Start/Stop Jet; kết nối lại thì bỏ trạng thái chờ cũ; bỏ log lặp mỗi chu kỳ poll | `AppController.*` |
| R22 | `OnConnectionLost()`: mất kết nối là cập nhật model + UI ngay | `AppController.*` |
| R23 | Bỏ mọi `sleep_for` trong worker: chờ trên hàng đợi, bị đánh thức bởi request mới hoặc `Interrupt()` khi dừng | `RequestQueue.h`, `AppController.cpp` |
| R24 | Stop Print / Stop Jet / Disconnect chen lên đầu hàng đợi (`PushFront`); poll nhường cho request của UI; timeout đọc print count 3000 -> 500 ms | `RequestQueue.h`, `AppController.cpp` |
| R25 | Giải phóng các `WM_APP_*` còn trong hàng đợi khi thoát; bỏ biến `static` trong `HandleDestroy` | `WindowManager.*` |
| R26 | `Logger` được tạo trước `g_windowManager` nên còn sống khi `~AppController` ghi log lúc thoát | `main.cpp` |
| R27 | `Logger` ghi UTF-8 (trước đây log dừng ở ký tự có dấu đầu tiên) | `Logger.h` |
| R28 | `SetPrintMessageName` có mutex | `AppController.*` |
| R29 | Test mới: `tests/AppControllerTests.cpp` (AppController thật + máy in giả), `tests/FakePrinter.h`; thêm test `RequestQueue`, `Logger` | `tests/` |
| R30 | `RciClient::Connect` huỷ được (`Disconnect()` đặt cờ), nhận biết kết nối bị từ chối ngay thay vì đợi hết timeout | `RciClient.*` |
| R31 | Đóng gói: `build_release.bat` -> `dist/LinxController.exe` (portable, CRT tĩnh) và `dist/LinxController_Setup.exe` (IExpress) | `build_release.bat`, `installer/` |

| R32 | Test case theo manual: `tests/ManualFlowTests.cpp` + `tests/TEST_CASES.md` (24 ca: kết nối, khung truyền, trình tự trạng thái, sản lượng). Kết quả 2026-11-16 ~19:00: 22 PASS, **2 FAIL** (TC-PRD-04, TC-PRD-05: logic hoàn thành sản lượng của ứng dụng — chưa sửa) | `tests/` |

### Trạng thái kiểm chứng (2026-11-16 ~18:30 +07:00)
- Bản debug `/Od /Zi /RTC1 /MDd /fsanitize=address`: `RciFrameTests` 58/58, `RciSimTests` 50/50, `AppControllerTests` 24/24 đạt.
- Số đo trong `AppControllerTests` với máy in giả trên loopback: UI biết mất kết nối sau ~350 ms; Stop Print tới máy ngay (~0 ms) dù đang poll chậm;
  `StopWorkerThread` ~1 ms khi máy in im lặng, ~30 ms khi đang chờ reconnect.
- Bản Release (`dist/LinxController.exe`): khởi động được, đóng cửa sổ thì thoát với mã 0, log ghi đủ tới bước cleanup cuối. Chỉ phụ thuộc DLL hệ thống.
- Bộ cài: đã giải nén thử để kiểm tra nội dung, **chưa chạy cài đặt thật**. **Chưa thử với máy in thật.**

### Còn lại / lưu ý
- File cài đặt và exe **chưa ký số**: Windows SmartScreen trên máy khác có thể cảnh báo "Unknown publisher".
- Watchdog jet (R21) 5 phút chưa có test tự động (không muốn test chạy 5 phút).
- Rò rỉ thông điệp (R25) không đo được bằng ASan trên Windows (không có leak detection); mới kiểm tra bằng đọc code.
- Các mục "Chưa giải quyết" của lô 1 (layout 157D, UTF-8 trên máy, chưa có ô nhập tên message trên UI, chưa hỗ trợ tải message 0x19, checksum tắt) vẫn còn nguyên.

## 2026-11-13 (lô sửa 1, ~17:30–18:30 +07:00)

| Mã | Nội dung | File chính | Căn cứ tài liệu |
|---|---|---|---|
| R01 | Cổng RCI mặc định 9100 -> **29043** (hằng `kRciDefaultPort`) | `CommonTypes.h`, `RciClient.*`, `AppController.cpp`, `PrinterModel.h` | Chapter 1, "Connecting the printer" |
| R02 | Unit test cho khung/checksum/parse reply (`tests/`) | `tests/RciFrameTests.cpp`, `tests/build_tests.bat` | Ví dụ hex ở Chapter 1 và Appendix D |
| R03 | Mọi lệnh ghi (Start/Stop Print, Load, Download...) kiểm tra ACK + Command ID, log C-STATUS khi NAK; `StartPrint` kiểm tra thêm P-STATUS | `RciClient.cpp` (`SendAndWaitAckEx`) | "Receiving data"; mô tả lệnh 17D |
| R04 | Bảng P-STATUS đổi sang **số thập phân** (10-13, 20-36, 255) | `RciWarnings.cpp` | "Printer fault codes (P-STATUS)" |
| R05 | Bổ sung C-STATUS 0x5B-0x66 | `RciWarnings.cpp` | Table 3-2 |
| R06 | Tìm `ESC ETX` theo cặp, tránh nhầm `ESC ESC 03` (dữ liệu 1B 03) là kết thúc khung | `RciClient.cpp` (`RciFindEscEtx`) | "Data transfer" |
| R07 | Quy trình in: bật jet -> Load Print Message (30D) message có sẵn -> Download Remote Field (29D) -> Start Print. Bỏ tên "JOBn" không tồn tại | `AppController.cpp` | Lệnh 30D, 29D, 17D |
| R08 | Remote field 158D: đọc độ dài bằng 157D, đệm khoảng trắng, báo lỗi nếu quá dài | `RciClient.cpp`, `AppController.cpp` | Lệnh 157D/158D |
| R09 | Nội dung in mã hoá UTF-8 (giữ tiếng Việt) cho 29D | `MessageBuilder.h` | "UTF-8 encoded message text" |
| R10 | Cờ `static` -> thành viên của `AppController` | `AppController.*` | (độ tin cậy) |
| R11 | Dừng worker trước khi lưu dữ liệu | `AppController.cpp` | (độ tin cậy) |
| R12 | `StopWorkerThread` viết lại: đóng socket + `join`, bỏ `std::async` + `detach` | `AppController.cpp` | (độ tin cậy) |
| R13 | `ErrMask` in hex đúng; `e.what()` -> wide đúng bằng `MultiByteToWideChar` | `AppController.cpp` | (độ chính xác log) |
| R14 | Dọn code chết, biến không dùng, thiếu kiểm tra kết nối | nhiều file | — |
| R15 | `RequestQueue::Clear()` và dùng trong cleanup | `RequestQueue.h`, `AppController.cpp` | — |
| R17 | Test tích hợp với máy in giả TCP loopback (`tests/RciSimTests.cpp`); build debug `/Od /Zi /RTC1 /fsanitize=address`; sửa test UTF-8 (escape `é`) | `tests/` | Ví dụ hex ở Chapter 1 / Appendix D |
| R16 | Giới hạn số lượng 1..999.999.999 | `AppController.cpp` | Lệnh 140D |

### Trạng thái kiểm chứng
- Biên dịch (`cl /Zs`, `/W3`): `AppController`, `RciClient`, `RciWarnings`, `PrintPersistStorage`, `UIManager`, `WindowManager`, `main` — sạch, không cảnh báo.
- 2026-11-13 18:5x +07:00, bản debug (`/Od /Zi /RTC1 /MDd /fsanitize=address`): `RciFrameTests` **39/39 đạt**, `RciSimTests` **45/45 đạt**, không có báo lỗi ASan/RTC.
- Máy in giả chỉ mô phỏng theo tài liệu; **chưa thử với máy in thật**. `AppController`/UI chưa có test tự động.

### Chưa giải quyết / cần xác nhận trên máy thật
- Layout reply của 157D (R08) suy ra từ bảng trong tài liệu (37 byte/field); nếu khác, code chỉ log lỗi và gửi nguyên giá trị.
- UTF-8 (R09) chỉ đúng khi bật "UTF-8 Message Text" trên máy; nếu tắt, máy sẽ in ký tự sai.
- Tên message cần load (R07) phải đặt bằng `AppController::SetPrintMessageName(...)`; hiện **chưa có ô nhập trên UI**, mặc định dùng message đang chọn trên máy.
- Mỗi lệnh vẫn chờ tối đa theo timeout socket (khoảng 3 giây) nên khi mất mạng worker có thể chậm phản hồi.
- Tải message mới lên máy (lệnh 0x19, định dạng Chapter 4) **chưa được hỗ trợ**; message phải được tạo sẵn trên máy.
- Trạng thái `paused` của `ConvertFromRciStatus` vẫn ánh xạ thành `Idle`.
- Tắt checksum trên máy (Appendix D) chưa được hỗ trợ: code luôn gửi và kiểm tra checksum.
- Repo vẫn còn file `.vs/` và `x64/` đang được git theo dõi (xem `.gitignore`).
