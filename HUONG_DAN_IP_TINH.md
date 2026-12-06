# Hướng dẫn đặt IP tĩnh cho máy chủ (máy tính chạy Linx Controller)

Phần mềm nói chuyện với máy in Linx qua **Ethernet, TCP cổng 29043**. Máy tính và máy in phải **cùng một dải mạng (subnet)** thì mới kết nối được. Nếu máy tính lấy IP tự động (DHCP) mà mạng xưởng không có máy cấp IP, hoặc nối cáp thẳng máy tính ↔ máy in, thì phải đặt **IP tĩnh** cho máy tính theo hướng dẫn dưới đây.

Áp dụng: Windows 10 / 11. Cần tài khoản **Administrator** trên máy tính.

---

## 1. Chuẩn bị: xác định IP của máy in

1. Trên bảng điều khiển máy in, mở phần cài đặt mạng / Ethernet (tên menu tuỳ model, xem tài liệu của máy) và ghi lại:
   - **Địa chỉ IP** của máy in, ví dụ `192.168.1.50`
   - **Subnet mask**, ví dụ `255.255.255.0`
2. Kiểm tra trên máy in đã bật **RCI qua Ethernet** (xem `tests/REAL_PRINTER_TESTS.md`, mục chuẩn bị).

## 2. Chọn IP cho máy tính

Quy tắc với subnet mask `255.255.255.0` (phổ biến nhất):

| Mục | Giá trị | Ví dụ (máy in `192.168.1.50`) |
|---|---|---|
| IP máy tính | **3 số đầu giống máy in**, số cuối khác máy in và khác mọi thiết bị khác, trong khoảng 1–254 | `192.168.1.10` |
| Subnet mask | Giống máy in | `255.255.255.0` |
| Default gateway | **Để trống** nếu chỉ nối máy in (cáp thẳng hoặc switch riêng). Chỉ điền khi mạng xưởng có router và quản trị mạng yêu cầu | (trống) |
| DNS | Để trống (không cần cho máy in) | (trống) |

> Không chắc IP nào còn trống: hỏi người quản lý mạng xưởng. Hai thiết bị trùng IP sẽ làm kết nối chập chờn.
> Subnet mask khác `255.255.255.0`: dùng đúng mask của máy in và hỏi quản trị mạng dải IP được phép.

Ghi lại giá trị đã chọn:

```
IP máy in      : ___.___.___.___
IP máy tính    : ___.___.___.___
Subnet mask    : ___.___.___.___
Card mạng dùng : ____________________   (tên trong mục 3, ví dụ "Ethernet")
```

---

## 3. Cách 1 — Đặt IP tĩnh bằng giao diện (khuyên dùng)

1. Nhấn **Windows + R**, gõ `ncpa.cpl`, nhấn **Enter** → mở cửa sổ **Network Connections**.
2. Tìm card mạng **có dây** đang cắm cáp tới máy in (thường tên **Ethernet**, **Ethernet 2**...).
   Không chắc card nào: rút cáp máy in ra — card nào chuyển sang *Network cable unplugged* là card đó; cắm lại cáp.
3. Nhấp chuột phải vào card → **Properties** (cần quyền Administrator).
4. Chọn **Internet Protocol Version 4 (TCP/IPv4)** → **Properties**.
5. Chọn **Use the following IP address** và điền:
   - **IP address**: IP máy tính (ví dụ `192.168.1.10`)
   - **Subnet mask**: ví dụ `255.255.255.0`
   - **Default gateway**: để trống (xem mục 2)
6. Phần DNS: chọn **Use the following DNS server addresses** và để trống cả hai ô.
7. Tích **Validate settings upon exit** (nếu có) → **OK** → **Close**.
8. Đợi khoảng 5 giây rồi sang mục 4 để kiểm tra.

---

## 4. Kiểm tra kết nối bằng lệnh ping

Mở **Command Prompt**: nhấn **Windows + R**, gõ `cmd`, nhấn **Enter** (không cần quyền Administrator).
Ví dụ dưới đây dùng IP máy in `192.168.1.50`, IP máy tính `192.168.1.10` — thay bằng IP thật.

### 4.1 Kiểm tra lần lượt từ gần đến xa

Làm theo thứ tự; bước nào lỗi thì dừng lại xử lý bước đó trước.

| Bước | Lệnh | Kiểm tra gì | Đạt khi |
|---|---|---|---|
| 1 | `ping 127.0.0.1` | Bộ TCP/IP của Windows | 4 dòng `Reply from 127.0.0.1` |
| 2 | `ping 192.168.1.10` | Card mạng máy tính đã nhận IP tĩnh | 4 dòng `Reply from 192.168.1.10` |
| 3 | `ping 192.168.1.50` | Cáp + máy in + cùng dải mạng | 4 dòng `Reply from 192.168.1.50`, `Lost = 0` |
| 4 | `powershell -Command "Test-NetConnection 192.168.1.50 -Port 29043"` | Cổng RCI của máy in (ping **không** kiểm tra cổng) | `TcpTestSucceeded : True` |

### 4.2 Các kiểu lệnh ping

| Mục đích | Lệnh | Ghi chú |
|---|---|---|
| Kiểm tra nhanh | `ping 192.168.1.50` | Gửi 4 gói |
| Gửi N gói, xem tỉ lệ mất gói | `ping -n 100 192.168.1.50` | Kiểm tra độ ổn định trước khi chạy sản xuất |
| Ping liên tục | `ping -t 192.168.1.50` | Dừng: **Ctrl + C**. Xem thống kê mà không dừng: **Ctrl + Break**. Dùng khi lắc cáp / cắm lại switch để tìm chỗ tiếp xúc kém |
| Chỉ dùng IPv4 | `ping -4 192.168.1.50` | Khi Windows tự chuyển sang IPv6 |
| Chọn card mạng gửi đi (máy có 2 card) | `ping -S 192.168.1.10 192.168.1.50` | `-S` = IP của card nối máy in. Đạt mà ping thường không đạt → Windows đang gửi nhầm qua card khác |
| Đổi thời gian chờ mỗi gói | `ping -w 200 -n 50 192.168.1.50` | `-w` tính bằng ms; mạng nội bộ phải trả lời dưới 200 ms |
| Gói lớn (kiểm tra cáp / switch kém) | `ping -l 1400 -n 50 192.168.1.50` | `-l` = số byte. Gói nhỏ đạt mà gói lớn mất → cáp hoặc switch có vấn đề |
| Gói lớn không chia nhỏ | `ping -f -l 1472 192.168.1.50` | Báo `Packet needs to be fragmented` → giới hạn MTU trên đường truyền (hiếm gặp trong mạng nội bộ) |
| Hiện tên thiết bị | `ping -a 192.168.1.50` | Biết IP đang thuộc thiết bị nào (nếu mạng có tên) |
| Ping gateway (chỉ khi có router) | `ping 192.168.1.1` | Bỏ qua nếu nối thẳng / switch riêng |

### 4.3 Ghi ping liên tục kèm giờ vào file (bắt lỗi chập chờn)

Dùng khi phần mềm thỉnh thoảng báo *Mất kết nối*: để chạy suốt ca rồi xem giờ nào mất gói, so với nhật ký của Linx Controller.

Mở **PowerShell** (Windows + R → `powershell`), chạy:

```
ping -t 192.168.1.50 | ForEach-Object { "{0}  {1}" -f (Get-Date -Format "yyyy-MM-dd HH:mm:ss"), $_ } | Tee-Object -FilePath "$env:USERPROFILE\Desktop\ping_mayin.txt"
```

- Dừng: **Ctrl + C**. File `ping_mayin.txt` nằm trên Desktop.
- Tìm dòng lỗi trong file:

```
Select-String -Path "$env:USERPROFILE\Desktop\ping_mayin.txt" -Pattern "timed out|unreachable|failure"
```

### 4.4 Lệnh hỗ trợ khác

| Mục đích | Lệnh | Đọc kết quả |
|---|---|---|
| Xem IP của máy tính | `ipconfig` | Card Ethernet có *IPv4 Address* đúng IP đã đặt; `169.254.x.x` = chưa nhận IP tĩnh |
| Xem chi tiết card | `ipconfig /all` | *DHCP Enabled: No*, *Physical Address* (MAC) |
| Kiểm tra cổng RCI | `powershell -Command "Test-NetConnection 192.168.1.50 -Port 29043"` | `TcpTestSucceeded : True` |
| Ping bằng PowerShell | `powershell -Command "Test-Connection 192.168.1.50 -Count 4"` | Có cột thời gian trả lời |
| Xem MAC của máy in | `arp -a 192.168.1.50` | Chạy sau khi ping. MAC thay đổi giữa các lần → **trùng IP** với thiết bị khác |
| Kiểm tra IP định đặt còn trống | Tắt / rút cáp máy in, rồi `ping 192.168.1.50` | Vẫn có trả lời → IP đó đang bị thiết bị khác dùng |
| Xoá bảng ARP (sau khi đổi IP / đổi máy in) | `arp -d *` (Command Prompt **Administrator**) | Rồi ping lại |
| Xem đường đi (chỉ khi qua router) | `tracert -d 192.168.1.50` | Nối thẳng / cùng switch: chỉ 1 dòng |

### 4.5 Đọc kết quả ping

| Kết quả | Nghĩa | Xử lý |
|---|---|---|
| `Reply from 192.168.1.50: bytes=32 time<1ms TTL=...` | Kết nối tốt | — |
| `time=` thường xuyên > 10 ms trong mạng nội bộ | Mạng chậm / quá tải / switch kém | Kiểm tra switch, cáp, thiết bị khác chiếm băng thông |
| `Request timed out.` | Gói đi nhưng không có trả lời | Sai IP máy in, máy in tắt hoặc chưa bật mạng, trùng IP |
| `Reply from 192.168.1.10: Destination host unreachable.` (trả lời từ **chính IP máy tính**) | Máy tính không tìm thấy máy in trong dải mạng | Khác dải mạng (so 3 số đầu + subnet mask), cáp chưa cắm, máy in tắt |
| `PING: transmit failed. General failure.` | Card mạng không gửi được | Card bị tắt, cáp rút, IP chưa đặt đúng; xem `ipconfig` |
| `Ping request could not find host ...` | Gõ sai địa chỉ | Gõ lại IP dạng số |
| `Lost = 0 (0% loss)` | Không mất gói | Đạt |
| `Lost` > 0 khi `ping -n 100` | Mất gói | Cáp / đầu RJ45 / switch / trùng IP; chạy mục 4.3 để biết thời điểm mất |

**Tiêu chí đạt trước khi chạy sản xuất:** `ping -n 100 192.168.1.50` → **0% loss**, *Maximum* ≤ 5 ms; và `Test-NetConnection ... -Port 29043` → `TcpTestSucceeded : True`.

