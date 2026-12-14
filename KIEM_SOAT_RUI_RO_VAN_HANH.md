# Kiểm soát rủi ro vận hành và phương án dự phòng — Linx Controller v2.1.2

Phiên bản tài liệu: 1.0 (10/12/2026) · Người lập: Security Engineer dự án

## 1. Phạm vi

- **Tài liệu này** nói về rủi ro khi **đưa phần mềm vào sản xuất**: mạng, máy in, máy tính, bản quyền, con người, phát hành, dữ liệu. Với mỗi rủi ro ghi rõ kiểm soát đang có, kiểm soát cần thêm và phương án dự phòng (PA) khi sự cố xảy ra.
- **Không trùng với** [tests/RISK_ASSESSMENT.md](tests/RISK_ASSESSMENT.md), file đó ghi lỗi logic phần mềm đo bằng `RiskTests` (D*, N*, T*, C*, E*). Ở đây chỉ dẫn mã của file đó khi rủi ro vận hành phụ thuộc vào lỗi phần mềm.
- Đặt IP và kiểm tra mạng: [HUONG_DAN_IP_TINH.md](HUONG_DAN_IP_TINH.md). Test trên máy thật: [tests/REAL_PRINTER_TESTS.md](tests/REAL_PRINTER_TESTS.md).

## 2. Thang đánh giá

Dùng chung thang với `RISK_ASSESSMENT.md` để hai tài liệu so sánh được với nhau:

- **Mức ảnh hưởng S1–S4:** S1 là sai sản lượng hoặc dừng sản xuất kéo dài và không có cảnh báo; S4 là ảnh hưởng nhỏ.
- **Khả năng xảy ra L:** Cao / TB / Thấp.
- **Ưu tiên:** P1 là xử lý trước khi chạy sản xuất; P2 xử lý trong đợt triển khai; P3 theo dõi.

Bổ sung riêng cho vận hành:

- **Thời gian dừng chấp nhận được (RTO):** tối đa **15 phút** để chuyển sang phương án dự phòng. Đây là giá trị đề xuất, **cần xưởng xác nhận**.
- **Dữ liệu mất chấp nhận được (RPO):** tiến độ in mất tối đa **2 s** (chu kỳ lưu `last_print_data.json`). Số in thật luôn đối chiếu được với bộ đếm trên máy in.

Trạng thái: ✅ đã có kiểm soát · ⚠️ có một phần · ❌ chưa có · ❓ cần xác minh

## 3. Danh mục rủi ro vận hành

### 3.1 Mạng / kết nối

| Mã | Rủi ro | S | L | P | Kiểm soát hiện có | Kiểm soát cần thêm | PA |
|---|---|---|---|---|---|---|---|
| OP-N1 | Mất kết nối giữa ca (cáp, switch, máy in khởi động lại) | S2 | TB | P2 | ✅ Tự nối lại mỗi 2 s; lượt in được giữ lại khi mất kết nối và nối tiếp được (R57, N4) | Cáp và switch riêng cho máy in, không dùng chung mạng văn phòng. Chạy tiêu chí ping 100 gói / 0% loss khi nghiệm thu | PA-01 |
| OP-N2 | Trùng IP hoặc DHCP cấp lại IP, gây kết nối chập chờn | S2 | TB | P2 | ⚠️ Có hướng dẫn IP tĩnh | Ghi IP của máy in và máy tính lên nhãn dán ở tủ điện. Đặt IP máy in ngoài dải DHCP | PA-01 |
| OP-N3 | **RCI không xác thực, không mã hoá**: bất kỳ máy nào trong cùng mạng đều gửi được lệnh tới cổng 29043 (in, dừng, đổi bản tin, SET) | S1 | Thấp–TB | **P1** | ⚠️ README yêu cầu mạng cách ly, nhưng chưa có gì kiểm tra hay bắt buộc | Tách VLAN hoặc switch riêng. Nếu buộc phải qua mạng xưởng thì ACL trên switch hoặc firewall chỉ cho IP máy tính điều khiển tới cổng 29043. Không mở cổng này ra Internet hoặc VPN | — |
| OP-N4 | Hai phần mềm (hoặc hai máy tính) cùng kết nối một máy in | S2 | Thấp | P2 | ❓ Chưa kiểm tra máy in có giới hạn 1 phiên TCP hay không | Xác minh trên máy thật. Quy định một máy in chỉ có một máy tính điều khiển | — |

### 3.2 Máy in

| Mã | Rủi ro | S | L | P | Kiểm soát hiện có | Kiểm soát cần thêm | PA |
|---|---|---|---|---|---|---|---|
| OP-P1 | Giả định "141D tăng 1 sau mỗi bản in" chưa được xác minh trên máy thật (C1). Nếu sai thì toàn bộ số sản lượng sai | S1 | ❓ | **P1** | ⚠️ Đã bỏ giả định ở SET (R57) | **Không chạy sản xuất trước khi qua RT-D** (SET 10, in 3, đọc 141D). Các lỗi 97D/141D trên máy thật vẫn đang chờ file `rci_trace` | PA-02 |
| OP-P2 | Phần mềm gửi lệnh dừng nhưng máy không dừng | S2 | Thấp | P2 | ✅ Gửi lại tối đa 3 lần rồi báo "HÃY DỪNG IN TRÊN MÁY" (R56) | Đào tạo vận hành viên: thấy cảnh báo này thì dừng ngay trên bảng điều khiển | PA-02 |
| OP-P3 | Thao tác trên bảng điều khiển máy khi đang in (đổi bản tin, xoá lỗi rồi in lại) | S1→S2 | TB | P2 | ✅ Phát hiện đổi bản tin, giữ lượt in (R56/R57: D3b, N1) | Quy định: trong ca chỉ thao tác trên phần mềm, trừ khi dừng khẩn cấp | PA-02 |
| OP-P4 | Thay hoặc sửa máy in (đổi bo mạch, đổi serial) | S2 | Thấp | P2 | ❌ Mã gia hạn gắn với serial máy in, nên đổi máy in thì không nhập được mã mới | Xem OP-L2 | PA-04 |

### 3.3 Máy tính điều khiển

| Mã | Rủi ro | S | L | P | Kiểm soát hiện có | Kiểm soát cần thêm | PA |
|---|---|---|---|---|---|---|---|
| OP-C1 | Mất điện máy tính hoặc phần mềm sập giữa ca | S2 | TB | P2 | ✅ Lưu tiến độ 2 s/lần, ghi qua file tạm; mở lại phần mềm thì nối tiếp được (N4b); có `crash_*.dmp` | **UPS** cho máy tính và switch (≥ 10 phút). Phần mềm tự chạy khi đăng nhập Windows | PA-05 |
| OP-C2 | Máy tính hỏng hẳn | S1 (dừng sản xuất) | Thấp | **P1** | ❌ Chưa có máy dự phòng. Bản quyền gắn với MachineGuid | Máy dự phòng cài sẵn (mục 5) | PA-03 |
| OP-C3 | Cài lại Windows hoặc đổi tài khoản Windows | S2 | Thấp | P2 | ❌ Mọi dữ liệu nằm trong `%LOCALAPPDATA%` (theo từng user). Cài lại Windows sẽ đổi MachineGuid | Dùng **một tài khoản Windows cố định** cho sản xuất. Sao lưu theo mục 6 trước khi cài lại | PA-03 |
| OP-C4 | Windows Update tự khởi động lại máy giữa ca | S2 | TB | P2 | ❌ | Đặt Active Hours trùng giờ ca, hoãn cập nhật và cập nhật vào ngày nghỉ | PA-05 |
| OP-C5 | Antivirus chặn hoặc cách ly `LinxController.exe` (file chưa ký số), hoặc khoá file `license.dat` | S2 | Thấp–TB | P2 | ❌ | Thêm loại trừ cho thư mục cài đặt và `%LOCALAPPDATA%\LinxController`. Ký số file exe (OP-R2) | PA-03 |
| OP-C6 | Ổ đĩa đầy | S3 | Thấp | P3 | ✅ Nhật ký tự xoá sau 90 ngày hoặc khi tổng quá 200 MB | Kiểm tra dung lượng trống trong checklist hằng tháng | — |

### 3.4 Bản quyền (giới hạn giờ chạy)

| Mã | Rủi ro | S | L | P | Kiểm soát hiện có | Kiểm soát cần thêm | PA |
|---|---|---|---|---|---|---|---|
| OP-L1 | Hết giờ bản quyền giữa ca hoặc ngoài giờ hành chính, gây **khoá IN/SET/KHỞI ĐỘNG** và dừng sản xuất | S1 | TB | **P1** | ⚠️ Nhắc khi còn ≤100 / ≤24 / ≤1 giờ; vẫn dừng in được khi đã hết hạn | Quy trình gia hạn khi còn **≤ 500 giờ** (khoảng 3 tuần nếu chạy 24/7). Người phụ trách theo dõi số giờ hằng tuần. ❓ Xác minh: lượt in đang chạy khi hết hạn có tự dừng đúng khi đủ sản lượng hay không | PA-04 |
| OP-L2 | Thay máy tính hoặc máy in thì mã cũ hết dùng được và phải xin mã mới | S2 | Thấp | P2 | ⚠️ Có công cụ cấp mã | Thoả thuận SLA với nhà cung cấp cho việc cấp mã (ví dụ ≤ 4 giờ làm việc) | PA-04 |
| OP-L3 | **Nhà cung cấp mất khoá riêng** hoặc người giữ khoá nghỉ việc, dẫn tới không cấp được mã cho bất kỳ khách hàng nào | S1 | Thấp | **P1** | ❌ Khoá riêng nằm ngoài repo (đúng), nhưng chưa có quy định sao lưu | Sao lưu khoá riêng **offline, mã hoá, đặt ở 2 nơi**, có ít nhất 2 người được uỷ quyền. Sao lưu cả `issued_codes.csv` (seq đã cấp) | PA-06 |
| OP-L4 | **Lộ khoá riêng**, ai có khoá cũng tự cấp được giờ không giới hạn | S2 (doanh thu) | Thấp | P2 | ⚠️ Phần mềm chỉ chứa khoá công khai | Máy chạy keygen không nối mạng. Nếu lộ: phát hành bản mới với khoá công khai mới (PA-06) | PA-06 |
| OP-L5 | `license.dat` và registry lệch nhau hoặc hỏng (antivirus, khôi phục từ bản sao lưu cũ, sửa tay), hệ thống coi như hết hạn | S1 (dừng sản xuất) | Thấp | P2 | ⚠️ Nhập một mã hợp lệ là mở lại được | ❓ Xác minh cách xử lý khi hai nơi lưu lệch nhau. **Không** khôi phục `license.dat` từ bản sao lưu cũ | PA-04 |

### 3.5 Con người / phân quyền

| Mã | Rủi ro | S | L | P | Kiểm soát hiện có | Kiểm soát cần thêm | PA |
|---|---|---|---|---|---|---|---|
| OP-H1 | **Mật khẩu Giám sát viên `1234` viết cứng trong code và ghi trong README**: ai cũng biết, không đổi được, không giới hạn số lần nhập sai | S2 | Cao | **P1** | ❌ README ghi rõ đây là kiểm soát vận hành, không phải bảo mật | Ngắn hạn: không phát README cho xưởng. Dài hạn: mật khẩu do từng xưởng đặt, lưu dạng hash có salt, giới hạn số lần nhập sai | — |
| OP-H2 | Nhập sai số lượng hoặc chọn sai bản tin | S2 | TB | P2 | ⚠️ Có nhật ký sự kiện | Checklist đầu ca: hai người cùng đối chiếu lệnh sản xuất với màn hình trước khi bấm IN | — |
| OP-H3 | Không biết ai đã thao tác (mọi người dùng chung cấp Vận hành viên, không có vết kiểm toán) | S3 | Cao | P3 | ❌ | Sổ giao ca ghi người vận hành, giờ, số đầu/cuối của bộ đếm máy | — |
| OP-H4 | Vận hành viên mới không biết xử lý sự cố | S2 | TB | P2 | ❌ | In mục 4 (PA-01, 02, 05, 08) dán tại máy. Đào tạo và diễn tập theo mục 7 | — |

### 3.6 Phát hành và cập nhật phần mềm

| Mã | Rủi ro | S | L | P | Kiểm soát hiện có | Kiểm soát cần thêm | PA |
|---|---|---|---|---|---|---|---|
| OP-R1 | Bản mới có lỗi khi đưa vào sản xuất | S1–S2 | TB | **P1** | ⚠️ Có bộ test tự động và RiskTests | Chỉ cập nhật khi **tất cả** test đạt và đã chạy RT trên máy thật. Giữ bản exe cũ để quay lại. Cập nhật đầu ca hoặc ngày nghỉ, không làm giữa ca | PA-07 |
| OP-R2 | Bộ cài và exe **chưa ký số**: SmartScreen hoặc antivirus chặn, và không xác minh được file nhận có đúng là bản đã build hay không | S2 | TB | P2 | ❌ | Ký Authenticode. Tối thiểu: gửi kèm **SHA-256** của từng file khi bàn giao và kiểm tra khi cài | — |
| OP-R3 | `install.cmd` gọi PowerShell `-ExecutionPolicy Bypass` | S4 | Thấp | P3 | ⚠️ Chỉ dùng để tạo shortcut, không tải gì từ ngoài | Giữ nguyên, nhưng ghi chú để bộ phận IT của xưởng không chặn nhầm | — |
| OP-R4 | Không biết xưởng đang chạy phiên bản nào | S3 | TB | P3 | ⚠️ Thẻ Giới thiệu | Ghi phiên bản cùng SHA-256 vào biên bản bàn giao (mục 8) | — |

### 3.7 Dữ liệu và truy vết

| Mã | Rủi ro | S | L | P | Kiểm soát hiện có | Kiểm soát cần thêm | PA |
|---|---|---|---|---|---|---|---|
| OP-D1 | `last_print_data.json` hỏng và bị ghi đè bằng giá trị mặc định khi khởi động (D5b) | S3 | Thấp | P3 | ⚠️ | Sửa D5b: đổi tên file hỏng thành `.bad` thay vì ghi đè. Đối chiếu số với bộ đếm máy in | PA-05 |
| OP-D2 | Nhật ký tự xoá sau 90 ngày, nên mất bằng chứng khi khách khiếu nại sản lượng | S3 | TB | P3 | ⚠️ Xuất được CSV | Sao lưu `logs\events_*.csv` hằng tháng (mục 6) | — |
| OP-D3 | File crash dump hoặc `rci_trace` gửi ra ngoài có thể chứa nội dung in của khách (mã lô, tên sản phẩm) | S3 | TB | P3 | ❌ | Chỉ gửi qua kênh nội bộ đã thống nhất. Xoá sau khi xử lý xong lỗi | — |

## 4. Phương án dự phòng (runbook)

> Nguyên tắc chung: **an toàn sản lượng trước, khôi phục phần mềm sau.** Khi nghi ngờ số liệu thì dừng in, ghi lại **bộ đếm trên máy in**, rồi mới xử lý.

### PA-01 — Mất kết nối / kết nối chập chờn
1. Xem phần mềm có tự nối lại trong khoảng 10 s hay không. Nối lại được thì tiếp tục, vì lượt in được giữ nguyên.
2. Không nối lại được: kiểm tra đèn cổng mạng ở máy tính, switch và máy in, rồi cắm lại cáp.
3. Chạy `ping <IP máy in>` và `Test-NetConnection <IP> -Port 29043` theo mục 4.1 của `HUONG_DAN_IP_TINH.md`.
4. Quá **5 phút** vẫn chưa nối được: chuyển sang **PA-08** (chạy bằng bảng điều khiển). Ghi giờ mất kết nối vào sổ giao ca.
5. Lỗi lặp lại trong ngày: chạy ping ghi ra file (mục 4.3 của `HUONG_DAN_IP_TINH.md`) suốt ca và gửi kèm `logs\linx_*.log`.

### PA-02 — Số liệu nghi sai hoặc máy không dừng
1. Phần mềm báo "HÃY DỪNG IN TRÊN MÁY", hoặc máy vẫn in dù đã đủ số: **dừng in trên bảng điều khiển máy in ngay**.
2. Ghi lại: số trên màn hình phần mềm, bộ đếm trên máy, số lượng mục tiêu và giờ.
3. Bật Debug (cần Giám sát viên) nếu lỗi còn lặp lại, rồi lưu `rci_trace_*.csv`.
4. Tính số in thật theo bộ đếm máy và báo QC xử lý số in thừa hoặc thiếu.

### PA-03 — Máy tính hỏng / thay máy tính
*Chuẩn bị trước (cold standby, xem mục 5):* máy dự phòng đã cài phần mềm, đã đặt IP tĩnh **giống máy chính**, đã có bản quyền riêng.
1. Tắt máy hỏng hoặc rút cáp mạng của nó, để không bị trùng IP.
2. Cắm cáp máy in vào máy dự phòng.
3. Chép `settings.json` từ bản sao lưu gần nhất (mục 6) vào `%LOCALAPPDATA%\LinxController\`. **Không chép `license.dat`**, vì file này gắn với từng máy.
4. Mở phần mềm, kết nối, kiểm tra tên bản tin và số lượng. Lượt in đang dở: tính phần còn thiếu theo bộ đếm máy và sổ giao ca, rồi SET số đó.
5. Mục tiêu: hoàn tất trong ≤ 15 phút.

### PA-04 — Hết hạn bản quyền / không nhập được mã
1. ⚙ Cài đặt › Bản quyền › "Sao chép thông tin". Thao tác này **phải đang kết nối với máy in** để đọc serial.
2. Gửi cho nhà cung cấp qua kênh đã thống nhất (ghi rõ trong mục 8).
3. Trong thời gian chờ mã: chạy theo **PA-08**.
4. Mã báo `WrongMachine` / `WrongPrinter`: đã đổi máy tính hoặc máy in, nên phải gửi lại thông tin mới.

### PA-05 — Phần mềm sập / mất điện / máy tự khởi động lại
1. Mở lại phần mềm. Phần mềm tự nối tiếp lượt in từ bản lưu cuối, sai lệch tối đa khoảng 2 s.
2. So số hiển thị với bộ đếm trên máy in. Lệch thì xử lý theo PA-02.
3. Gửi `logs\crash_*.dmp` và `crash_*.txt` (nếu có) cho bộ phận phát triển.
4. Sập lần thứ 2 trong cùng ca: chuyển sang PA-08 và báo kỹ thuật.

### PA-06 — Sự cố khoá riêng cấp mã (phía nhà cung cấp)
- **Mất khoá:** khôi phục từ bản sao lưu offline. Không còn bản sao lưu nào thì phải phát hành phiên bản mới với cặp khoá mới, cài lại cho mọi khách hàng và cấp mã mới cho từng máy. Trong thời gian đó khách chạy theo PA-08.
- **Lộ khoá:** sinh cặp khoá mới, build bản mới với `LicensePublicKey.h` mới, cập nhật cho khách theo PA-07. Mã đã cấp bằng khoá cũ sẽ hết hiệu lực khi cài bản mới, nên cần **cấp bù** số giờ còn lại cho khách hợp lệ dựa trên `issued_codes.csv`.

### PA-07 — Quay lại phiên bản cũ (rollback)
1. Đóng phần mềm.
2. Chép bản `LinxController.exe` cũ (đã lưu theo mục 6) đè vào `%LOCALAPPDATA%\Programs\LinxController\`.
3. Mở lại, kiểm tra phiên bản ở thẻ Giới thiệu, kiểm tra kết nối và in thử 1 bản.
4. ❓ Cần xác minh khi phát hành mỗi bản: bản cũ có đọc được `settings.json` và `last_print_data.json` do bản mới ghi hay không. Nếu không đọc được thì phải kèm bản sao lưu dữ liệu tương ứng.

### PA-08 — Vận hành không có phần mềm (chế độ thủ công)
1. Trên bảng điều khiển máy in: chọn bản tin, nhập nội dung và đặt bộ đếm hoặc số lượng theo tài liệu máy Linx.
2. Ghi bộ đếm đầu và cuối vào sổ giao ca. Theo dõi số lượng bằng tay.
3. Khi phần mềm hoạt động lại: **không** bấm IN ngay. Đối chiếu số đã in thủ công trước, rồi mới SET số còn lại.

## 5. Thiết bị và tài nguyên dự phòng

| Hạng mục | Yêu cầu | Trạng thái |
|---|---|---|
| Máy tính dự phòng | Cài sẵn đúng phiên bản phần mềm, đặt IP tĩnh giống máy chính (tắt khi không dùng), đã kích hoạt bản quyền | ❌ |
| UPS | Cho máy tính và switch, tối thiểu 10 phút | ❌ |
| Cáp mạng và switch dự phòng | 1 cáp RJ45 đã kiểm tra, 1 switch | ❌ |
| Bộ cài các phiên bản | Bản đang chạy và bản trước đó, kèm SHA-256 | ❌ |
| Runbook in giấy | PA-01, 02, 05, 08 dán tại máy | ❌ |
| Liên hệ | Kỹ thuật xưởng, nhà cung cấp (cấp mã), bộ phận phát triển: ghi trong mục 8 | ❌ |

## 6. Sao lưu

| Dữ liệu | Vị trí | Tần suất | Ghi chú |
|---|---|---|---|
| `settings.json` | `%LOCALAPPDATA%\LinxController\` | Sau mỗi lần đổi cài đặt | Dùng lại được trên máy dự phòng |
| `logs\events_*.csv` | `%LOCALAPPDATA%\LinxController\logs\` | Hằng tháng | Bằng chứng sản lượng, vì file tự xoá sau 90 ngày |
| `last_print_data.json` | `%LOCALAPPDATA%\LinxController\` | Không cần | Chỉ có giá trị tức thời, đã có bộ đếm máy và sổ giao ca |
| `license.dat` + registry `HKCU\Software\LinxController\License` | — | **Không sao lưu để khôi phục** | Gắn với từng máy, khôi phục bản cũ có thể bị coi là sửa (OP-L5) |
| `LinxController.exe` (bản đang chạy và bản trước) | Thư mục cài đặt | Mỗi lần cập nhật | Dùng cho PA-07 |
| **Khoá riêng + `issued_codes.csv`** (nhà cung cấp) | Ngoài repo | Mỗi lần cấp mã | Mã hoá, offline, 2 nơi, 2 người giữ |

## 7. Kiểm tra định kỳ và diễn tập

| Tần suất | Nội dung |
|---|---|
| Đầu ca | Kết nối OK; đối chiếu bản tin và số lượng với lệnh sản xuất; xem số giờ bản quyền còn lại |
| Hằng tuần | Số giờ bản quyền: còn ≤ 500 giờ thì bắt đầu xin gia hạn (PA-04) |
| Hằng tháng | `ping -n 100` đạt 0% loss; dung lượng ổ đĩa; sao lưu `events_*.csv`; bật máy dự phòng và kiểm tra |
| 6 tháng | Diễn tập PA-03 (chuyển sang máy dự phòng) và PA-08 (chạy thủ công), đo thời gian thực tế so với RTO |
| Mỗi lần phát hành | Chạy toàn bộ test + RiskTests + RT trên máy thật; kiểm tra rollback (PA-07) |

## 8. Thông tin triển khai (điền khi bàn giao)

```
Xưởng / dây chuyền     : ______________________
Phiên bản đang chạy    : ______  SHA-256 exe: ________________________________
IP máy in / máy tính   : ___.___.___.___ / ___.___.___.___
Máy tính dự phòng      : ______________________
Liên hệ kỹ thuật xưởng : ______________________
Liên hệ cấp mã bản quyền (kênh + SLA): ______________________
Liên hệ phát triển     : ______________________
```

## 9. Việc cần làm (theo ưu tiên)

| # | Việc | Rủi ro | P | Loại |
|---|---|---|---|---|
| 1 | Xác minh 141D / 97D trên máy thật (đang chờ `rci_trace`) trước khi chạy sản xuất | OP-P1 | P1 | Test |
| 2 | Cách ly mạng RCI (VLAN hoặc switch riêng, ACL cổng 29043) | OP-N3 | P1 | Hạ tầng |
| 3 | Quy trình sao lưu khoá riêng cấp mã (offline, 2 nơi, 2 người) | OP-L3 | P1 | Quy trình |
| 4 | Ngưỡng gia hạn ≤ 500 giờ + người phụ trách; xác minh hành vi khi hết hạn giữa lượt in | OP-L1 | P1 | Quy trình + test |
| 5 | Máy tính dự phòng + UPS | OP-C1, OP-C2 | P1 | Hạ tầng |
| 6 | Mật khẩu Giám sát viên đặt được theo từng xưởng, lưu hash, giới hạn số lần nhập sai | OP-H1 | P1 | Code |
| 7 | Quy trình phát hành: tất cả test đạt, có SHA-256, giữ bản cũ | OP-R1, OP-R4 | P1 | Quy trình |
| 8 | Ký số exe và bộ cài | OP-R2, OP-C5 | P2 | Phát hành |
| 9 | Chặn Windows Update giữa ca, loại trừ antivirus | OP-C4, OP-C5 | P2 | Hạ tầng |
| 10 | Xác minh xử lý khi `license.dat` và registry lệch nhau | OP-L5 | P2 | Test |
| 11 | Sửa D5b (đổi tên file hỏng thành `.bad`, không ghi đè) | OP-D1 | P3 | Code |

## 10. Lịch sử tài liệu

| Ngày | Phiên bản | Nội dung |
|---|---|---|
| 10/12/2026 | 1.0 | Lập lần đầu: 30 rủi ro vận hành, 8 phương án dự phòng |
