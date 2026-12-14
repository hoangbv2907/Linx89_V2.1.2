# Ghi chú dữ liệu request RCI — đối chiếu khi debug

Dùng cùng cửa sổ **Debug RCI** (⚙ Cài đặt › Debug › ON) hoặc file `%LOCALAPPDATA%\LinxController\logs\rci_trace_YYYY-MM-DD.csv`.
Mọi ví dụ hex dưới đây được **sinh bằng chính code của phần mềm** (`RciClient::BuildFrame` cho TX, khung trả lời dùng trong bộ test cho RX) bằng `tests\GenRciExamples.cpp`, nên checksum và byte ESC khớp đúng những gì phần mềm gửi/nhận.
Tài liệu gốc: *Linx RCI Reference Manual MP65969-7*. Kết nối: **TCP cổng 29043**. Cập nhật: 13/12/2026 (theo code R60 — **định dạng 97D / 141D đã đối chiếu với máy in thật**, trace 07/12 và 12/12/2026).

---

## 1. Cách đọc một dòng trong cửa sổ Debug

```
14:05:31.207  TX >>  Request Message Print Count (141D)  [22 byte]
            1B 02 8D 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 1B 03 6E
14:05:31.207  RX <<  Request Message Print Count (141D)  [12 byte]  ACK P=00 C=00 dữ liệu 4 byte, sau 1 ms
            1B 06 00 00 8D 14 00 00 00 1B 03 56
```

| Phần | Ý nghĩa |
|---|---|
| `TX >>` / `RX <<` | Phần mềm gửi / máy trả lời. TX và RX của cùng một lệnh luôn đi liền nhau |
| `[n byte]` | Số byte trên dây, **đã gồm** byte ESC chèn thêm (xem mục 2) |
| `ACK` / `NAK` | Máy chấp nhận / từ chối lệnh |
| `P=..` | P-STATUS: lỗi của **máy** (mục 6.1). `00` = không lỗi |
| `C=..` | C-STATUS: lỗi của **lệnh** (mục 6.2). Với NAK đây là lý do từ chối |
| `sau N ms` | Thời gian từ lúc gửi tới lúc nhận đủ khung trả lời |
| `không có trả lời ... LỖI: timeout` | Hết thời gian chờ (mục 3) mà máy không trả lời |
| `(bỏ qua N lần hỏi giống trước)` | Lệnh hỏi định kỳ **14H và 8DH** chỉ được ghi khi dữ liệu thay đổi; N là số lần giống hệt bị bỏ qua |

File CSV có các cột: `Thời gian, Hướng, Lệnh (hex), Tên lệnh, Số byte, Dữ liệu (hex), Ghi chú`.

---

## 2. Cấu trúc khung

**Khung gửi (TX):**

```
1B 02 | CMD | dữ liệu ... | 1B 03 | CHK
ESC STX                     ESC ETX
```

**Khung trả lời (RX):**

```
1B 06 | P-STATUS | C-STATUS | CMD | dữ liệu ... | 1B 03 | CHK      (ACK)
1B 15 | P-STATUS | C-STATUS | CMD |             | 1B 03 | CHK      (NAK)
```

- **CHK** = `0x100 − (tổng các byte từ STX/ACK/NAK đến ETX, KHÔNG tính các byte 1B) & 0xFF`.
  Ví dụ 14H: `02 + 14 + 03 = 19` → `100 − 19 = E7` → khung `1B 02 14 1B 03 E7`.
- **Byte 1B trong dữ liệu / CMD / CHK được gửi thành `1B 1B`** (ESC đôi). Khi đối chiếu, bỏ 1 byte 1B của mỗi cặp.
  Ví dụ SET 27 (27 = 0x1B): `1B 02 8C 1B 1B 00 00 00 ...` — dữ liệu thật là `1B 00 00 00`.
- Số nhiều byte (count, độ dài) là **little-endian** (byte thấp trước): 100 = `64 00 00 00`; 42 = `2A 00 00 00`.
- Tên bản tin trong 8CH/8DH/1EH: **16 byte**, ASCII, kết thúc bằng `00`, đệm `00`. **Toàn `00` = bản tin đang tải trên máy.**
- Tên bản tin có dấu tiếng Việt: máy thay ký tự có dấu bằng khoảng trắng (`Bản tin_1` → `B n tin_1` = `42 20 6E 20 74 69 6E 5F 31`); tên dài bị cắt còn 15 ký tự.
- RX phải có **CMD trùng với lệnh vừa gửi**. Khác → phần mềm bỏ khung đó (log `⚠️ Bỏ trả lời muộn của lệnh 0xXX`) và chờ tiếp.

---

## 3. Bảng lệnh phần mềm gửi

| CMD (hex / dec) | Tên | Dữ liệu gửi | Dữ liệu trả lời (sau CMD) | Chờ tối đa | Phần mềm gửi khi |
|---|---|---|---|---|---|
| **14H / 20D** | Request Status | (không) | `jetState(1) printState(1) errorMask(4, LE)` | 500 ms | Hỏi định kỳ 300 ms; đầu mỗi thao tác IN / chọn bản tin / làm mới danh sách; sau lệnh dừng không có ACK |
| **8DH / 141D** | Request Message Print Count | tên 16 byte (toàn 00) | **Máy thật: chỉ `count(4, LE)`** (không có tên). Tài liệu: `count(4) tên(16)` — phần mềm nhận cả hai | 500 ms (3000 ms khi Tải về) | Khi máy đang in: mỗi 300 ms, **100 ms khi gần đủ**; đọc mốc trước Start Print (lỗi thì thử lại 1000 ms); khi máy vừa ngừng in |
| **8CH / 140D** | Set Message Print Count | `count(4, LE)` + tên 16 byte (toàn 00) | (không) | 3000 ms | Bấm **SET** |
| **1EH / 30D** | Load Print Message | tên 16 byte + `printCount(2, LE)` | (không) | 3000 ms | Bấm IN (count = số lượng, tối đa 65535); chọn bản tin (count = 0) |
| **9DH / 157D** | Request Remote Field Data | (không) | `n(1)` + n × [`1C` tên(32) maxChars(1) autoLoad(1) 00 00] | 3000 ms | Bấm IN; gửi nội dung; Tải về; sau khi kết nối; sau khi chọn bản tin |
| **9EH / 158D** | Download Remote Field Data (theo tên) | `01` tên field + `00` + giá trị UTF-8 **đệm khoảng trắng đúng bằng maxChars** + `00` | (không) | 3000 ms | Bấm IN; gửi nội dung |
| **11H / 17D** | Start Print | (không) | (không). **ACK nhưng P≠00 = máy KHÔNG in** | 3000 ms | Bấm IN (bước cuối) |
| **12H / 18D** | Stop Print | (không) | (không) | **700 ms** lần 1, 2000 ms lần 2, 3 | Bấm DỪNG; đủ sản lượng; máy đổi sang bản tin khác. Không ACK → hỏi 14H, còn in thì gửi lại (tối đa 3 lần) |
| **0FH / 15D** | Start Jet | (không) | (không) | 10000 ms | Bật jet; bấm IN khi jet đang tắt |
| **10H / 16D** | Stop Jet | (không) | (không) | 10000 ms | Tắt jet |
| **98H / 152D** | Request Serial Number | (không) | serial 9 byte (8 ký tự + `00`) | 2000 ms | Sau khi kết nối (dùng cho mã gia hạn) |
| **61H / 97D** | Request Data Directory | `4D` ('M') | **`4D` + số bản tin(2, LE)** + mỗi bản tin 41 byte: `29 00` size(2) EHT(1) width(2) delay(2) **tên(16)** raster(16) | 1000 ms | Sau khi kết nối; làm mới danh sách. **Máy đang in → NAK C=14** |
| **AEH / 174D** | Enhanced Error Request | (không) | `mask1(4, LE) mask2(4, LE)` — Table 2-12: mask1 bit 24/25 **không tìm thấy hộp mực / dung môi**, 26/27 hộp không hợp lệ, 28/29 hộp hết hạn; mask2 bit 0/1 sai loại mực / dung môi. Máy không hỗ trợ → NAK C=11 | 500 ms | Mỗi 5 s (1 s khi đang khởi động jet); **ngay trước Start Jet**. Chỉ 8800/8900/Linx 10 |

> 1DH (29D, Download Remote Field) vẫn có trong code nhưng **không còn dùng** từ R47 (thay bằng 9EH).

---

## 4. Ví dụ khung thật

### 4.1 Gửi (TX)

| Lệnh | Khung |
|---|---|
| 14H Status | `1B 02 14 1B 03 E7` |
| 8DH đọc số đếm (bản tin hiện hành) | `1B 02 8D 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 1B 03 6E` |
| 8CH SET 100 | `1B 02 8C 64 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 1B 03 0B` |
| 8CH SET 27 (có ESC đôi) | `1B 02 8C 1B 1B 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 1B 03 54` |
| 1EH tải `MSG1`, count 100 | `1B 02 1E 4D 53 47 31 00 00 00 00 00 00 00 00 00 00 00 00 64 00 1B 03 61` |
| 9DH đọc remote field | `1B 02 9D 1B 03 5E` |
| 9EH `RemoteField1` = `AB` (field 5 ký tự → `AB` + 3 khoảng trắng) | `1B 02 9E 01 52 65 6D 6F 74 65 46 69 65 6C 64 31 00 41 42 20 20 20 00 1B 03 F8` |
| 11H Start Print | `1B 02 11 1B 03 EA` |
| 12H Stop Print | `1B 02 12 1B 03 E9` |
| 0FH Start Jet | `1B 02 0F 1B 03 EC` |
| 10H Stop Jet | `1B 02 10 1B 03 EB` |
| 98H Serial | `1B 02 98 1B 03 63` |
| 61H danh sách bản tin | `1B 02 61 4D 1B 03 4D` |

### 4.2 Trả lời (RX)

| Tình huống | Khung | Đọc |
|---|---|---|
| 14H: jet chạy, không in | `1B 06 00 00 14 00 02 00 00 00 00 1B 03 E1` | jet=00 (chạy), print=02 (idle), mask=0 |
| 14H: đang in | `1B 06 00 00 14 00 04 00 00 00 00 1B 03 DF` | print=04 |
| 14H: cảnh báo Ink Low | `1B 06 00 00 14 00 02 08 00 00 00 1B 03 D9` | mask = `08 00 00 00` → bit 3 |
| 14H: lỗi máy | `1B 06 07 00 14 04 02 00 00 00 00 1B 03 D6` | P=07 (Ink Tank Empty), jet=04 (Fault) |
| 8DH (máy thật): bộ đếm 20 | `1B 06 00 00 8D 14 00 00 00 1B 03 56` | count = `14 00 00 00` = 20, **không có tên** |
| 8DH (kiểu tài liệu): 42 bản, `MSG1` | `1B 06 00 00 8D 2A 00 00 00 4D 53 47 31 00 … 00 1B 03 28` | count = 42, tên `MSG1` |
| 61H (máy thật): 1 bản tin | `1B 06 00 00 61 4D 01 00 29 00 DF 00 06 5C 00 00 00 42 20 6E 20 74 69 6E 5F 31 00 … 31 36 20 53 54 44 20 4C 49 4E 00 … 1B 03 9E` | 44 byte = `4D` + `01 00` + 41; tên `B n tin_1` |
| 61H (máy thật): 23 bản tin | `1B 06 00 00 61 4D 17 00 29 00 …` (954 byte trên dây) | 946 byte = 3 + 23 × 41 |
| 61H (máy thật): không có bản tin | dữ liệu `4D 00 00` | 3 byte |
| 9DH: 1 field `RemoteField1`, 5 ký tự | `1B 06 00 00 9D 01 1C 52 65 6D 6F 74 65 46 69 65 6C 64 31 00 … 00 05 01 00 00 1B 03 B6` | n=1, maxChars=05 |
| 98H: serial `SN123456` | `1B 06 00 00 98 53 4E 31 32 33 34 35 36 00 1B 03 89` | |
| ACK 11H (bắt đầu in OK) | `1B 06 00 00 11 1B 03 E6` | |
| ACK 11H nhưng **không in** | `1B 06 07 00 11 1B 03 DF` | P=07 → phần mềm báo lỗi, không coi là đang in |
| ACK 12H | `1B 06 00 00 12 1B 03 E5` | |
| ACK 8CH | `1B 06 00 00 8C 1B 03 6B` | |
| NAK 0FH: jet đang chạy | `1B 15 00 13 0F 1B 03 C6` | C=13 Jet not idle |
| NAK 11H: chưa có bản tin | `1B 15 00 2E 11 1B 03 A9` | C=2E Print command: No message |
| NAK 9EH: sai tên/độ dài field | `1B 15 00 17 9E 1B 03 33` | C=17 Parameter rejected |
| NAK 61H: máy đang in | `1B 15 00 14 61 1B 03 73` | C=14 Print not idle |

---

## 5. Trình tự lệnh theo thao tác

Khi đối chiếu, tìm đúng chuỗi lệnh dưới đây trong cửa sổ Debug (các lệnh hỏi định kỳ 14H/8DH có thể xen giữa).

| Thao tác | Chuỗi lệnh | Ghi chú |
|---|---|---|
| **Kết nối** | TCP 29043 → `14H` (kiểm tra là máy in, thử 2 lần) → `14H` → `98H` → `14H` → `61H 'M'` → (`8DH` nếu chưa biết bản tin) → `9DH` → `8DH` | `61H` bị bỏ nếu máy đang in. **`14H` không trả lời → ngắt ngay, không gửi `98H/61H/9DH`**, log `❌ Thiết bị … nhận kết nối TCP nhưng KHÔNG trả lời lệnh RCI` (sai IP / không phải máy in) |
| **Hỏi định kỳ** | `14H` mỗi 300 ms; khi máy đang in thêm `8DH` mỗi 300 ms (100 ms khi gần đủ); `AEH` (174D) mỗi 5 s | 5 lần `14H` liên tiếp lỗi → coi là mất kết nối |
| **Bật jet** | `14H` → `AEH` → `0FH` | Không gửi `0FH` khi: bit 3/4 (mực/dung môi thấp), P≠00, jet Fault, 174D mask1 bit 24–29 / mask2 bit 0–1 (hộp mực-dung môi), jet đang chạy. Log `⛔ Không khởi động jet: …` |
| **IN (lượt mới)** | `14H` → (`14H` → `AEH` → `0FH` nếu jet tắt) → `1EH` tên + số lượng → `9DH` → `9EH` → `8DH` (mốc) → `11H` | Bấm DỪNG trong lúc này → các bước sau bị huỷ, **không có `11H`** |
| **IN tiếp** (sau DỪNG, cùng nội dung) | Giống lượt mới; log `▶️ In tiếp: đã in X/Y` | Số đã in giữ nguyên, chỉ in phần còn thiếu |
| **`11H` không có trả lời** | `11H` (timeout 3 s) → `14H` | `14H` báo đang in → vẫn theo dõi và tự dừng khi đủ |
| **Đủ sản lượng** | `8DH` (count ≥ mục tiêu) → `12H` | Không ACK trong 700 ms → `14H` → `12H` (2 s) → … tối đa 3 lần |
| **DỪNG** | `12H` (như trên) | Lệnh dừng chen lên đầu hàng đợi; chưa kết nối thì không gửi gì, báo lỗi |
| **Máy vừa ngừng in** | `14H` (print ≠ đang in) → `8DH` | Đọc số đếm lần cuối, log `⏸️ Máy ngừng in` / `📊 Kết thúc lượt in` |
| **SET** | `8CH` count | Lần đọc `8DH` kế tiếp chỉ lấy mốc |
| **Bù / Trừ** | (không gửi lệnh nào) | Chỉ đổi mục tiêu trong phần mềm |
| **Chọn bản tin** | `14H` → `1EH` tên, count 0 → `9DH` → `8DH` | Máy đang in → không gửi `1EH` |
| **Làm mới danh sách bản tin** | `14H` → `61H 'M'` (→ `8DH`) | |
| **Tải về** | `9DH` → `8DH` | |
| **Gửi nội dung** | `9DH` → `9EH` | |
| **Bật / tắt jet** | `0FH` / `10H` rồi `14H` định kỳ tới khi jet đổi trạng thái | Chờ tối đa 5 phút |

---

## 6. Bảng giải mã

### 6.1 Trả lời 14H (Status)

| Byte | Giá trị | Phần mềm hiểu là |
|---|---|---|
| jetState | `00` | Jet đang chạy |
| | `01` | Đang khởi động |
| | `02` | Đang dừng |
| | `03` | Jet tắt |
| | `04` | **Jet Fault** (lỗi) |
| printState | `02` | Không in (idle) |
| | `00`, `04`, `06` | **Đang in** |
| errorMask | 4 byte LE | Bit cảnh báo, bảng dưới |

**Bit cảnh báo (errorMask):** 0 No Time of Flight · 1 Shutdown Incomplete · 2 Over Speed (Print Trigger) · 3 Ink Low · 4 Solvent Low · 5 Over Speed (No Remote Data) · 6 Scheduled Maintenance · **7 Printhead Cover Off** · 8 Over Speed (Synchronous Data) · 9 Over Speed (Line Speed) · 10 Over Speed (Compensation) · 11 Safety Override Active · 12 Low Pressure · 13 Under Speed (Line Speed) · 14 Over Speed (Asynchronous Data) · **16 User Data Corrupt** · **17 Memory Corrupt** · **18 No Message in Memory** · 20 Remote Error · **22 Corrupt Program Data** · 27 Print Go After Schedule End · 31 Extended Errors Present.
Bit **in đậm** chặn lệnh IN. Đổi byte sang bit: byte 1 = bit 0–7, byte 2 = bit 8–15, … Ví dụ `80 00 01 00` = bit 7 + bit 16.

### 6.2 P-STATUS (lỗi máy, **số thập phân**, hiển thị hex trong khung)

| Hex | Dec | Lỗi | Hex | Dec | Lỗi |
|---|---|---|---|---|---|
| 01 | 1 | Print Head Temperature | 14 | 20 | Printer Over Temperature |
| 02 | 2 | EHT Trip | 15 | 21 | Service Module Removed |
| 03 | 3 | Phase Failure | 16 | 22 | Unable to fill Service Module |
| 04 | 4 | Time of Flight | 17 | 23 | Charge Amplifier Trip |
| 05 | 5 | 300V Power Supply | 18–19 | 24–25 | RAM / Flash Memory Low |
| 06 | 6 | Hardware Safety Trip | 1A | 26 | Service Module Requires Replacement |
| **07** | **7** | **Ink Tank Empty** | 1B | 27 | Valid UNIC Chip Not Found |
| 08 | 8 | Internal Spillage | 1C–1F | 28–31 | Pump / Pressure Reading |
| **0A** | **10** | **Solvent Tank Empty** | 20–21 | 32–33 | Valve Drive 1 / 2 Failure |
| 0B | 11 | Jet Misaligned | 22 | 34 | Pump Stalled |
| 0C | 12 | Pressure Limit | 23 | 35 | Unable to Fill Solvent Buffer Tank |
| 0D | 13 | Viscosity | 24 | 36 | Printhead Fault |
| | | | FF | 255 | Other Fault |

Chú ý: P-STATUS `14` (hex) = 20 = *Printer Over Temperature*, **không phải** 14 thập phân.
**Mọi P-STATUS khác `00` đều chặn lệnh IN** (07, 0A có thông báo riêng: hết mực / hết dung môi); jetState `04` cũng chặn.

### 6.3 C-STATUS hay gặp (lý do NAK)

| Hex | Ý nghĩa | Thường gặp khi |
|---|---|---|
| 08 | Invalid checksum | Khung gửi sai (lỗi phần mềm hoặc nhiễu) |
| 11 | Invalid command | Máy không hỗ trợ lệnh |
| 12 | Jet not running | Lệnh cần jet chạy |
| 13 | Jet not idle | `0FH` khi jet đang chạy |
| 14 | Print not idle | `61H` / đổi bản tin khi máy đang in |
| 16 | Number of bytes in command | Độ dài dữ liệu sai (vd `1EH` khác 18 byte) |
| 17 | Parameter rejected | `9EH`: sai tên field hoặc độ dài ≠ maxChars |
| 24 | Unknown message | `1EH`: tên bản tin không có trên máy |
| 2D | Print command: Jet not running | `11H` khi jet tắt |
| 2E | Print command: No message | `11H` khi chưa tải bản tin |
| 2F / 30 | Jet command: Ink / Solvent low | `0FH` |
| 3B | No print message loaded | `9EH` / `1DH` khi chưa tải bản tin |
| 3F | No remote fields in message | Bản tin không có remote field |
| 40 | Number of remote characters | `1DH`: tổng ký tự sai |
| 42 / 43 | Remote buffer now / still full | Gửi dữ liệu nhanh hơn máy in |
| 51 | Printer busy | Máy bận, thử lại |

Bảng đầy đủ: `src/rci/RciWarnings.cpp` (`DecodeCStatus`).

---

## 7. Dấu hiệu bất thường khi đối chiếu

| Thấy trong Debug / nhật ký | Nghĩa | Kiểm tra |
|---|---|---|
| `không có trả lời — LỖI: timeout` | Máy không trả lời trong thời gian chờ (mục 3) | Dây mạng, IP, máy treo; 5 lần `14H` liên tiếp → phần mềm ngắt |
| `⚠️ Bỏ trả lời muộn của lệnh 0xXX (đang chờ lệnh 0xYY)` | Trả lời của lệnh trước tới muộn, đã bị bỏ | Máy phản hồi chậm; xem `sau N ms` của các lệnh gần đó |
| `⚠️ Bỏ N byte trả lời muộn của lệnh trước` | Có dữ liệu cũ còn trong socket trước khi gửi lệnh mới | Như trên |
| `❌ Reply sai Command ID` | CMD trong RX khác lệnh gửi | So byte thứ 5 của RX với byte thứ 3 của TX |
| `❌ Reply không hợp lệ (sai khung/checksum)` | Tính lại CHK theo mục 2 | Nhiễu, khung bị cắt |
| `ACK` cho `11H` nhưng P≠00 | Máy nhận lệnh nhưng **không in** | Xem P-STATUS (mục 6.2) |
| `12H` lặp 2–3 lần | Máy không ACK lệnh dừng kịp (encoder dừng giữa bản in) | Bình thường nếu lần sau ACK; hết 3 lần → **dừng tay trên máy** |
| Màn hình máy báo thiếu hộp mực/dung môi nhưng `14H` không có bit nào | Đúng tài liệu: các cảnh báo này chỉ có trong `AEH` (174D) | Xem RX của `AEH`: mask1 byte thứ 4 (bit 24–31) |
| `NAK` cho `0FH`, C=2F / 30 | Jet command: Ink low / Solvent low | Châm mực/dung môi; phần mềm báo lý do |
| `0FH` ACK nhưng jet vẫn `03` | Máy huỷ khởi động (mực/dung môi thấp, thiếu hộp) | Log `⛔ Máy huỷ khởi động jet` |
| `8DH` count giảm | Bộ đếm bị đặt lại trên máy | Phần mềm chờ lần đọc sau xác nhận; giảm về giá trị nhỏ (đặt lại) thì cộng tiếp |
| `8DH` count nhảy / giảm bất thường, được lần đọc sau xác nhận | Đổi bản tin trên bảng điều khiển (máy thật **không trả tên** trong `8DH` nên chỉ nhận ra qua bộ đếm) | Log `⛔ Bộ đếm máy thay đổi bất thường` → không cộng, lấy mốc mới, gửi `12H`; bấm IN lại = in tiếp |
| Tên bản tin trong `8DH` khác bản tin đang in (chỉ với máy có trả tên) | Đổi bản tin trên bảng điều khiển | Phần mềm tạm ngừng đếm và gửi `12H` |
| `9EH` bị NAK 17 | Độ dài giá trị ≠ maxChars của `9DH` | So số byte giá trị (trước `00` cuối) với maxChars |

---

## 8. Cập nhật lại ví dụ

Khi đổi cách dựng khung (`RciClient::BuildFrame`), chạy lại công cụ sinh ví dụ rồi chép vào mục 4:

```
cl /I"..\Linx v2.1.2\include" /std:c++17 /EHsc /DUNICODE /D_UNICODE /MD GenRciExamples.cpp ^
   "..\Linx v2.1.2\src\rci\RciClient.cpp" "..\Linx v2.1.2\src\debug\RciTrace.cpp" "..\Linx v2.1.2\src\rci\RciWarnings.cpp" ws2_32.lib
GenRciExamples.exe
```

(chạy trong thư mục `tests` từ Developer Command Prompt).
