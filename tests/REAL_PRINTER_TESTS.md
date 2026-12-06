# Danh sách test với MÁY IN THẬT (Linx 8800 / 8900 / CJ400 qua RCI, cổng 29043)

Các mục dưới đây mới chỉ được kiểm chứng với máy in giả (`LinxSim`, simulator Python) theo cách đọc manual MP65969-7.
Cần chạy trên máy thật để xác nhận. Ghi kết quả vào cột **KQ** (Đạt / Lỗi / Không áp dụng) và ghi chú (thời gian đo, mã lỗi, ảnh chụp).

**Chuẩn bị**
- Ghi lại: model máy, phiên bản phần mềm máy in (menu About / lệnh 81D), IP, firmware.
- Trên máy in: RCI over Ethernet bật; ghi lại trạng thái các tùy chọn *Use Checksum*, *UTF-8 Message Text*, *Wait For Stop Print*, *Keepalive*, *Autoload Remote Fields*, *Clear Buffers*.
- Có ít nhất 2 bản tin; tốt nhất 4 bản tin, mỗi bản tin 1 remote field với độ dài khác nhau (giống simulator: MSG1..MSG4, 10/5/8/3 ký tự).
- Có cảm biến (photocell) hoặc cách tạo lệnh in thật; nếu có encoder thì ghi tốc độ dây chuyền.
- Mở ⚙ Cài đặt › Nhật ký › Mở thư mục nhật ký để lấy file `events_*.csv` và `linx_*.log` sau mỗi nhóm test.

Ký hiệu ưu tiên: **P1** = tính năng mới / chưa từng chạy với máy thật; **P2** = đã chạy một phần; **P3** = kiểm tra lại.

---

## A. Kết nối và đọc thông tin máy

| Mã | Ưu tiên | Nội dung | Bước | Mong đợi | KQ |
|---|---|---|---|---|---|
| RT-A01 | P2 | Kết nối | Nhập IP, bấm Kết nối | Nối < 3 s; trạng thái Idle/Ready đúng với máy | |
| RT-A02 | **P1** | Serial máy in (152D) | Sau khi nối, xem ⚙ › Bản quyền | Hiện đúng serial như trên máy (8 ký tự) | |
| RT-A03 | **P1** | Danh sách bản tin (97D `M`) | Sau khi nối, mở ô chọn bản tin | Đủ tên các bản tin trên máy, đúng chính tả; không lỗi "Không đọc được danh sách bản tin" | |
| RT-A04 | **P1** | Kích thước field tự nạp khi kết nối (R47) | Kết nối, KHÔNG bấm Tải Về | Ô nội dung giới hạn đúng số ký tự của field của bản tin hiện hành | |
| RT-A05 | P2 | Rút cáp mạng khi đang nối | Rút cáp ~10 s rồi cắm lại | Báo mất kết nối < 2–3 s; tự nối lại **1 lần** (MAX_RECONNECT_ATTEMPTS = 1); hết lượt thì báo lỗi, bấm Kết nối lại được | |
| RT-A06 | P3 | Tắt máy in khi đang nối | Tắt nguồn máy in | Báo mất kết nối, không treo phần mềm | |
| RT-A07 | P2 | Keepalive của máy | Bật *Keepalive*, để phần mềm nối 5 phút không thao tác | Kết nối không bị máy đóng (phần mềm hỏi status liên tục) | |

## B. Chọn bản tin và kích thước field

| Mã | Ưu tiên | Nội dung | Bước | Mong đợi | KQ |
|---|---|---|---|---|---|
| RT-B01 | **P1** | Chọn bản tin (30D + 157D + 141D) | Chọn lần lượt từng bản tin trong ô chọn | Máy chuyển đúng bản tin (xem trên màn hình máy); phần mềm hiện đúng tên + độ dài field của TỪNG bản tin | |
| RT-B02 | **P1** | 157D trả field theo bản tin hay toàn máy | Chọn bản tin có field khác nhau, ghi lại tên/độ dài phần mềm hiện | Ghi rõ: máy trả field **của bản tin đang tải** hay **danh sách toàn máy** (ảnh hưởng cách hiển thị kích thước) | |
| RT-B03 | **P1** | Chọn bản tin khi đang in | Đang in, thử đổi bản tin / làm mới danh sách | Ô chọn bị khóa; không gửi 97D/30D (97D bị máy từ chối NAK 20 khi đang in) | |
| RT-B04 | P2 | Bản tin bị xóa trên máy | Xóa 1 bản tin trên máy, chọn nó ở phần mềm | Báo lỗi 30D, tự làm mới danh sách | |
| RT-B05 | P3 | Bản tin không có remote field | Chọn bản tin không có field | Cảnh báo "không có remote field"; không cho in với nội dung | |

## C. Gửi nội dung và in

| Mã | Ưu tiên | Nội dung | Bước | Mong đợi | KQ |
|---|---|---|---|---|---|
| RT-C01 | **P1** | In với nội dung gửi bằng 158D (R47, thay 29D) | Nhập nội dung ngắn hơn field, SET số lượng, IN | Máy in ra đúng nội dung (đệm khoảng trắng đủ độ dài); không NAK | |
| RT-C02 | **P1** | In trên từng bản tin MSG1..MSG4 (độ dài 10/5/8/3) | Lặp RT-C01 cho từng bản tin | Bản tin nào cũng in đúng, không NAK 23 / NAK 64 | |
| RT-C03 | P2 | Nội dung dài hơn field | Nhập dài hơn kích thước field | Phần mềm từ chối trước khi gửi, máy không đổi | |
| RT-C04 | P2 | Tiếng Việt / UTF-8 | Bật *UTF-8 Message Text*, in "Hà Nội" | In đúng dấu; độ dài tính theo ký tự | |
| RT-C05 | P2 | Upload (158D theo tên) | Bấm Upload với nội dung mới khi không in | Field trên máy đổi đúng nội dung | |
| RT-C06 | P2 | Download (Tải Về) | Bấm Tải Về | Đúng tên bản tin + print count như trên máy | |
| RT-C07 | P2 | Chặn in khi máy lỗi (R34) | Tạo tình huống hết mực / mở nắp / lỗi chưa xóa | Phần mềm không cho in, hiện lý do; hết lỗi thì in được | |

## D. Số lượng, sản lượng, dừng khi đủ

| Mã | Ưu tiên | Nội dung | Bước | Mong đợi | KQ |
|---|---|---|---|---|---|
| RT-D01 | P2 | Chiều đếm 140D/141D | SET 10, in 10 bản | Số đã in trên phần mềm tăng 0→10 khớp số bản in thật | |
| RT-D02 | **P1** | Dừng khi đủ, tốc độ thấp | 1–2 bản/s, mục tiêu 20 | Máy dừng đúng 20, không in thừa | |
| RT-D03 | **P1** | Dừng khi đủ, tốc độ cao (R54: hỏi 100 ms khi gần đủ) | Tốc độ cao nhất của dây chuyền, mục tiêu 100; lặp 5 lần | Ghi **số bản in thừa** mỗi lần (mục tiêu ≤ 1–2 bản ở 10 bản/s) | |
| RT-D04 | **P1** | Đo độ trễ thật | Trong `linx_*.log`/Wireshark: thời gian giữa 2 lần hỏi 8DH khi gần đủ, và thời gian máy trả lời 14H / 8DH / 12H | Ghi lại ms trung bình / lớn nhất (manual KHÔNG nêu thời gian phản hồi) | |
| RT-D05 | **P1** | *Wait For Stop Print* bật | Bật tùy chọn trên máy, lặp RT-D03 | Lệnh dừng được ACK trong ≤ 1,5 s; phần mềm không báo lỗi timeout; ghi số bản in thừa | |
| RT-D06 | **P1** | Dừng khi dùng encoder, dây chuyền dừng giữa bản in | Dừng dây chuyền đúng lúc đang in rồi bấm DỪNG | Ghi lại máy có trả lời lệnh dừng không (manual: có thể không trả lời, cần gửi dừng 2 lần) | |
| RT-D07 | P2 | In bù / in trừ khi đang in (R37) | Đang in, nhập +5 rồi -3, bấm Điều chỉnh | Mục tiêu đổi đúng, không gián đoạn in, dừng đúng mục tiêu mới | |
| RT-D08 | P3 | Dừng tay | Đang in bấm DỪNG | Máy dừng in, jet vẫn chạy | |

## E. Jet

| Mã | Ưu tiên | Nội dung | Bước | Mong đợi | KQ |
|---|---|---|---|---|---|
| RT-E01 | P2 | Khởi động jet | Bấm KHỞI ĐỘNG từ Idle | Hiện "đang khởi động" suốt quá trình; ghi thời gian thật tới Ready | |
| RT-E02 | P2 | Tắt jet | Bấm DỪNG jet | Hiện "đang dừng" tới khi Stopped (manual: tới 4 phút); ghi thời gian thật | |
| RT-E03 | P3 | Bấm lặp khi đang chuyển trạng thái | Bấm KHỞI ĐỘNG/DỪNG nhiều lần | Không gửi lệnh trùng; không kẹt trạng thái | |

## F. Cảnh báo và lỗi máy in

| Mã | Ưu tiên | Nội dung | Bước | Mong đợi | KQ |
|---|---|---|---|---|---|
| RT-F01 | P2 | Cảnh báo bật/tắt | Tạo cảnh báo (mực thấp, nắp…) rồi xử lý | Ô CẢNH BÁO hiện đúng tên, tự xóa khi hết; có dòng trong `events_*.csv` | |
| RT-F02 | P2 | Giải mã P-STATUS / C-STATUS | So nội dung phần mềm hiện với màn hình máy | Đúng tên lỗi theo `RciWarnings.cpp`; ghi lại mã nào hiện "chưa đặt tên" | |

## G. Bản quyền (cần serial máy thật)

| Mã | Ưu tiên | Nội dung | Bước | Mong đợi | KQ |
|---|---|---|---|---|---|
| RT-G01 | **P1** | Cấp mã với serial thật | Sao chép thông tin → `LicenseKeygenGui.exe` tạo mã → dán, Kích hoạt (đăng nhập Giám sát) | Kích hoạt thành công, số giờ tăng đúng | |
| RT-G02 | **P1** | Mã dùng với máy in khác | Kích hoạt mã khi nối máy in khác serial | Báo "sai máy in", không cộng giờ | |
| RT-G03 | P2 | Dùng lại mã đã kích hoạt | Kích hoạt lại cùng mã | Báo "đã dùng" | |

## H. Phần mềm (làm cùng lúc với các nhóm trên)

| Mã | Ưu tiên | Nội dung | Bước | Mong đợi | KQ |
|---|---|---|---|---|---|
| RT-H01 | P2 | Phân quyền (R51) | Mở phần mềm; vào ⚙; bấm XÓA NHẬT KÝ | Mặc định Vận hành, không hỏi mật khẩu; ⚙ chỉ xem; XÓA NHẬT KÝ hỏi mật khẩu Giám sát (1234) | |
| RT-H02 | P2 | Nhật ký chỉ giữ thông báo quan trọng (R52) | Sau một ca test, mở `events_*.csv` | Có kết nối, bắt đầu in, đủ sản lượng, dừng, đổi bản tin, cảnh báo, lỗi; không có dòng thông tin thường | |
| RT-H03 | P3 | Chạy liên tục | Để phần mềm nối + in nhiều giờ (qua nửa đêm nếu được) | Không treo, không rò bộ nhớ (Task Manager), file log sang ngày mới | |
| RT-H04 | **P1** | Debug gửi/nhận (R55) | Đăng nhập Giám sát › ⚙ › Debug: ON; kết nối, chọn bản tin, IN tới đủ; xem cửa sổ Debug RCI rồi Xem dữ liệu đã lưu | Mọi lệnh có TX/RX đúng (ACK, không NAK lạ); 14H/8DH chỉ hiện khi đổi; thời gian phản hồi ghi được (dùng cho RT-D04); file `rci_trace_*.csv` mở được bằng Excel | |

---

**Sau khi test:** gửi lại file này (đã điền KQ), `events_*.csv`, `linx_*.log`, và nếu được một bản chụp Wireshark (lọc `tcp.port == 29043`) của RT-D03/D04 để chỉnh chu kỳ hỏi và cách dừng cho đúng máy thật.
