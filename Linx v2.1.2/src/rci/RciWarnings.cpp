/*
giải mã các mã trạng thái (status code) và cảnh báo (warning mask)
từ máy in khi nhận được qua RCI (Remote Command Interface)
chức năng chính:
- format số hex thành chuỗi dễ đọc
- gép danh sách chuỗi thành 1 chuỗi
- giải mã P-STATUS (mã lỗi máy in)
- giải mã C-STATUS (mã lỗi lệnh)
- giải mã Warning Mask (mã cảnh báo dạng bitmask)
*/
#include "rci/RciWarnings.h"
#include <sstream>
#include <iomanip>

// chuyển 1 byte thành chuỗi hex 2 ký tự, ví dụ 0x1A -> "1A"
static std::wstring Hex2(uint8_t v) {
	std::wstringstream ws;  // sử dụng wstringstream để format hex với các manipulators
	ws << std::hex << std::uppercase << std::setfill(L'0') << std::setw(2) << (int)v; // dạng hex - chữ hoa - nếu thiếu số thì fill bằng 0 - độ rộng 2 ký tự - cast v sang int để in ra số thay vì ký tự
    return ws.str();
}

// chuyển 32-bit thành chuỗi hex 8 ký tự, ví dụ 0x1234ABCD -> "1234ABCD"
static std::wstring Hex8(uint32_t v) {
    std::wstringstream ws;  
    ws << std::hex << std::uppercase << std::setfill(L'0') << std::setw(8) << v;
    return ws.str();
}

// gép các chuỗi trong vector thành 1 chuỗi duy nhất, ngăn cách bởi ( ", ")
std::wstring JoinList(const std::vector<std::wstring>& v, const wchar_t* sep) {
    std::wstringstream ws;
	for (size_t i = 0; i < v.size(); ++i) { // duyệt qua từng chuỗi trong vector
		if (i) ws << sep;   // nếu không phải chuỗi đầu tiên thì thêm dấu phân cách
		ws << v[i]; // thêm chuỗi hiện tại vào output
    }
    return ws.str();
}

/*
P - STATUS là mã lỗi liên quan đến trạng thái máy in
Manual Linx 8800/8900 RCI
[2026-11-13 R04] Bảng P-STATUS trong tài liệu (MP65969-7, "Printer fault codes (P-STATUS)")
ghi mã theo SỐ THẬP PHÂN (01-08, 10-13, 20-36, 255). Trước đây code dùng các số đó như hex
(0x10 = 16...) nên mã 10-13 và 20-36 bị giải mã sai. Đã đổi sang literal thập phân.
*/
std::wstring DecodePStatus(uint8_t p) {
    switch (p) {
    case 0: return L"No fault";

    case 1: return L"Print Head Temperature";
    case 2: return L"EHT Trip";
    case 3: return L"Phase Failure";
    case 4: return L"Time of Flight";
    case 5: return L"300V Power Supply";
    case 6: return L"Hardware Safety Trip";
    case 7: return L"Ink Tank Empty";
    case 8: return L"Internal Spillage";

    case 10: return L"Solvent Tank Empty";
    case 11: return L"Jet Misaligned";
    case 12: return L"Pressure Limit";
    case 13: return L"Viscosity";

    case 20: return L"Printer Over Temperature";
    case 21: return L"Service Module Removed";
    case 22: return L"Unable to fill Service Module";
    case 23: return L"Charge Amplifier Trip";
    case 24: return L"RAM Low Fault";
    case 25: return L"Flash Memory Low Fault";
    case 26: return L"Service Module Requires Replacement";
    case 27: return L"Valid UNIC Chip Not Found";
    case 28: return L"Pump Drive Failure";
    case 29: return L"Pressure Reading At Maximum";
    case 30: return L"Pressure Reading Suspect";
    case 31: return L"Pressure Reading At Minimum";
    case 32: return L"Valve Drive 1 Failure";
    case 33: return L"Valve Drive 2 Failure";
    case 34: return L"Pump Stalled";
    case 35: return L"Unable to Fill Solvent Buffer Tank";
    case 36: return L"Printhead Fault";

    case 255: return L"Other Fault";

    default:
        return L"Unknown P-STATUS (" + std::to_wstring((int)p) + L" / 0x" + Hex2(p) + L")";
    }
}

// C-STATUS là mã lỗi liên quan đến lệnh gửi đến máy in
std::wstring DecodeCStatus(uint8_t c) {
    switch (c) {
    case 0x00: return L"No command errors";

        // Link/serial layer
    case 0x01: return L"Parity error";
    case 0x02: return L"Framing error";
    case 0x03: return L"Data overrun";
    case 0x04: return L"Serial break";
    case 0x05: return L"Receive buffer overflow";
    case 0x06: return L"Command start";
    case 0x07: return L"Command end";
    case 0x08: return L"Invalid checksum";

        // Command / state / parameter validation
    case 0x11: return L"Invalid command";
    case 0x12: return L"Jet not running";
    case 0x13: return L"Jet not idle";
    case 0x14: return L"Print not idle";
    case 0x15: return L"Message edit in progress";
    case 0x16: return L"Number of bytes in command";
    case 0x17: return L"Parameter rejected";
    case 0x18: return L"Minimum string length";
    case 0x19: return L"Maximum string length";
    case 0x1A: return L"Minimum value";
    case 0x1B: return L"Maximum value";
    case 0x1C: return L"Memory full";
    case 0x1D: return L"No character sets";
    case 0x1E: return L"No barcodes";
    case 0x1F: return L"No logos";
    case 0x20: return L"No date formats";
    case 0x21: return L"PROM-based data set specified";
    case 0x22: return L"Unknown data set";
    case 0x23: return L"No messages";
    case 0x24: return L"Unknown message";
    case 0x25: return L"Field too large";
    case 0x26: return L"Additional message overwrite";
    case 0x27: return L"Non-alphanumeric character";
    case 0x28: return L"Positive value";

        // Trigger/print specific
    case 0x29: return L"Trigger print: Photocell mode";
    case 0x2A: return L"Trigger print: Print idle";
    case 0x2B: return L"Trigger print: Already printing";
    case 0x2C: return L"Trigger print: Cover off";
    case 0x2D: return L"Print command: Jet not running";
    case 0x2E: return L"Print command: No message";

        // Jet command warnings/errors
    case 0x2F: return L"Jet command: Ink low";
    case 0x30: return L"Jet command: Solvent low";
    case 0x31: return L"Jet command: Print fail";
    case 0x32: return L"Jet command: Print in progress";
    case 0x33: return L"Jet command: Phase";
    case 0x34: return L"Jet command: Time of flight";
    case 0x35: return L"Calibrate printhead: Try later";
    case 0x36: return L"Calibrate printhead: Failed";

        // Message / raster / remote field
    case 0x37: return L"Message too large";
    case 0x38: return L"Pixel RAM overflow";
    case 0x39: return L"Invalid message format";
    case 0x3A: return L"Invalid field type";
    case 0x3B: return L"No print message loaded";
    case 0x3C: return L"Invalid print mode";
    case 0x3D: return L"Invalid failure condition";
    case 0x3E: return L"Invalid buffer divisor";
    case 0x3F: return L"No remote fields in message";
    case 0x40: return L"Number of remote characters";
    case 0x41: return L"Remote data too large";

        // NOTE: may be returned with ACK as warning
    case 0x42: return L"Remote buffer now full";
    case 0x43: return L"Remote buffer still full";

    case 0x44: return L"Field data exceeds message end";
    case 0x45: return L"Invalid remote field type";
    case 0x46: return L"Invalid while display enabled";

        // Other
    case 0x4F: return L"Too many messages specified";
    case 0x51: return L"Printer busy";
    case 0x52: return L"Unknown raster";
    case 0x53: return L"Invalid field length";
    case 0x54: return L"Duplicate name";
    case 0x55: return L"Invalid barcode linkage";
    case 0x56: return L"Data set in ROM";
    case 0x57: return L"Data set in use";
    case 0x58: return L"Invalid field height";

        // Production schedule
    case 0x59: return L"Production schedule: No message schedules";
    case 0x5A: return L"Production schedule: Too many message schedules";
    // [2026-11-13 R05] Bổ sung mã 0x5B-0x66 theo Table 3-2 (các mã 0x5D/0x5E "Not used")
    case 0x5B: return L"Production schedule: Unknown message schedule";
    case 0x5C: return L"Production schedule: Duplicate message schedule";
    case 0x5F: return L"Incorrect trigger mapping";
    case 0x60: return L"Not valid RCI data";
    case 0x61: return L"Invalid jet state";
    case 0x62: return L"Execution of command failed";
    case 0x63: return L"Printer is in IDLE state";
    case 0x64: return L"Printer is in invalid UI state";
    case 0x65: return L"Incompatible format";
    case 0x66: return L"Unknown line";

    default:
        return L"Unknown C-STATUS (0x" + Hex2(c) + L")";
    }
}

// Warning Mask là một bitmask 32-bit, mỗi bit đại diện cho một cảnh báo cụ thể
// chức năng của hàm này là giải mã 32-bit warning mask: kiểm tra từng bit trong mask và nếu bit đó được set (bằng 1), 
// thì thêm cảnh báo tương ứng vào danh sách output
// ví dụ: nếu bit 0 và bit 3 được set, thì sẽ có cảnh báo "No Time of Flight" và "Ink Low"
std::vector<std::wstring> DecodeWarningMask(uint32_t mask) {
	std::vector<std::wstring> out; // tạo một vector để chứa các cảnh báo đã giải mã
	if (mask == 0) return out;      // nếu mask là 0 thì không có cảnh báo nào, trả về vector rỗng

	// helper lambda function để kiểm tra từng bit và thêm cảnh báo vào output nếu bit đó được set
    auto add_if = [&](int bit, const wchar_t* text) {
		if (mask & (1u << bit)) out.emplace_back(text); // nếu bit tại vị trí 'bit' được set trong mask, thì thêm 'text' vào vector output
        };

    add_if(0, L"No Time of Flight");   
    add_if(1, L"Shutdown Incomplete");
    add_if(2, L"Over Speed (Print Trigger)");
    // [2026-12-13 R60] MP65969-7 Table 3-3: 8800/8900 báo bit 3/4 là "Ink/Solvent Cartridge Empty" (3.78).
    // Bit này bật trước khi khởi động jet -> máy KHÔNG khởi động jet (MP65969-7 "Ink Low"/"Solvent Low").
    add_if(3, L"Ink Low (8800/8900: Ink Cartridge Empty)");
    add_if(4, L"Solvent Low (8800/8900: Solvent Cartridge Empty)");
    add_if(5, L"Over Speed (No Remote Data)");
    add_if(6, L"Printer Requires Scheduled Maintenance");
    add_if(7, L"Printhead Cover Off");
    add_if(8, L"Over Speed (Synchronous Data)");
    add_if(9, L"Over Speed (Line Speed)");
    add_if(10, L"Over Speed (Compensation)");
    add_if(11, L"Safety Override Active");
    add_if(12, L"Low Pressure");
    add_if(13, L"Under Speed (Line Speed)");
    add_if(14, L"Over Speed (Asynchronous Data)");

    add_if(16, L"User Data Corrupt");
    add_if(17, L"Memory Corrupt");
    add_if(18, L"No Message in Memory");

    add_if(20, L"Remote Error");
    add_if(22, L"Corrupt Program Data");
    add_if(27, L"Print Go After Schedule End");

    add_if(31, L"Extended Errors Present");

    // optional: show unknown bits for debug
    // (nếu bạn muốn debug, có thể add thêm đoạn scan bits chưa mapping)

    return out;
}

// ============================================================
// [2026-11-18 R34/R35] Cảnh báo hiển thị trên UI + điều kiện chặn in
// ============================================================
// Các bit warning làm máy không thể in đúng: Printhead Cover Off(7), User Data Corrupt(16), Memory Corrupt(17),
// No Message in Memory(18), Corrupt Program Data(22).
static const uint32_t kBlockingWarningMask =
    (1u << 7) | (1u << 16) | (1u << 17) | (1u << 18) | (1u << 22);

std::vector<std::wstring> BuildActiveWarnings(uint8_t pStatus, uint8_t jetState, uint32_t errorMask) {
    std::vector<std::wstring> out;
    if (pStatus != 0) out.push_back(L"LỖI: " + DecodePStatus(pStatus) + L" (P-STATUS " + std::to_wstring((int)pStatus) + L")");
    if (jetState == 0x04) out.push_back(L"LỖI: Jet Fault");
    uint32_t known = 0;
    for (const auto& w : DecodeWarningMask(errorMask)) out.push_back(L"Cảnh báo: " + w);
    // bit chưa có tên trong bảng giải mã: vẫn báo để người dùng không bỏ sót
    static const int kNamed[] = { 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,16,17,18,20,22,27,31 };
    for (int b : kNamed) known |= (1u << b);
    for (int b = 0; b < 32; ++b)
        if ((errorMask & (1u << b)) && !(known & (1u << b)))
            out.push_back(L"Cảnh báo: bit " + std::to_wstring(b) + L" (chưa đặt tên)");
    return out;
}

// [2026-12-13 R60] Enhanced Error Request (174D / AEH) - MP65969-7 Table 2-12 (chỉ 8800/8900, Linx 10).
// "Không tìm thấy hộp mực/dung môi" CHỈ có ở đây: lệnh 14H không báo (trace 12/12: màn hình máy báo thiếu hộp, 14H mask chỉ 0x40).
std::vector<std::wstring> DecodeEnhancedErrors(uint32_t m1, uint32_t m2) {
    std::vector<std::wstring> out;
    struct B { int mask; int bit; const wchar_t* text; };
    static const B kBits[] = {
        { 1, 0, L"Restart In Progress (3.24)" },
        { 1, 1, L"Service Module Removed (3.41)" },
        { 1, 2, L"Service Module Requires Commissioning (3.42)" },
        { 1, 3, L"Solvent Tank Needs Commissioning (3.75)" },
        { 1, 4, L"Service Module Replacement Due Within One Month (3.45)" },
        { 1, 5, L"Pump Pressure Failure (3.46)" },
        { 1, 6, L"Pump RPM Failure (3.47)" },
        { 1, 7, L"Pump RPM Limit Reached (3.48)" },
        { 1, 8, L"Pump Current Limit Exceeded (3.49)" },
        { 1, 9, L"Valve Supply (3.50)" },
        { 1, 10, L"Pump Oscillating (3.51)" },
        { 1, 11, L"Pump Power Limit Reached (3.52)" },
        { 1, 14, L"Printhead Over Temperature (3.56)" },
        { 1, 15, L"EHT Trip (3.57)" },
        { 1, 16, L"Internal Spillage (3.58)" },
        { 1, 17, L"Low Battery (3.59)" },
        { 1, 18, L"Reset System Clock (3.60)" },
        { 1, 19, L"Reverted To System Settings From Last Successful Powerdown (3.65)" },
        { 1, 20, L"System Settings Not Found, Reverted To Defaults (3.66)" },
        { 1, 21, L"Field Truncation (3.68)" },
        { 1, 22, L"Remote Field Not Found (3.69)" },
        { 1, 23, L"Jet Start Failure - Do Not Switch Off! (3.71)" },
        { 1, 24, L"Không tìm thấy hộp mực - Ink Cartridge Not Found (3.73)" },
        { 1, 25, L"Không tìm thấy hộp dung môi - Solvent Cartridge Not Found (3.74)" },
        { 1, 26, L"Hộp mực không hợp lệ - Invalid Ink Cartridge (3.79)" },
        { 1, 27, L"Hộp dung môi không hợp lệ - Invalid Solvent Cartridge (3.80)" },
        { 1, 28, L"Hộp mực hết hạn - Ink Cartridge Expired (3.81)" },
        { 1, 29, L"Hộp dung môi hết hạn - Solvent Cartridge Expired (3.82)" },
        { 2, 0, L"Sai loại mực - Wrong Ink Type (3.83)" },
        { 2, 1, L"Sai loại dung môi - Wrong Solvent Type (3.84)" },
        { 2, 2, L"Easi-Change Service Key Not Found (3.85)" },
        { 2, 3, L"Invalid Easi-Change Service Key (3.86)" },
        { 2, 4, L"Easi-Change Service Key Already (3.87)" },
        { 2, 5, L"Daylight Saving Time Started (3.89)" },
        { 2, 6, L"Daylight Saving Time Ended (3.90)" },
        { 2, 7, L"Over Speed (Line Sensor) (3.91)" },
        { 2, 8, L"Under Speed (Line Sensor) (3.92)" },
        { 2, 9, L"Line Sensor Missing (3.93)" },
        { 2, 10, L"Line Object Error (Line Sensor) (3.94)" },
        { 2, 11, L"Service Module Replacement Recommended (3.95)" },
        { 2, 12, L"Air Filter Cleaning Recommended (3.96)" },
        { 2, 13, L"Over Speed (Delay-Update Missed) (3.97)" },
        { 2, 14, L"Over Speed (Delay-Update Late) (3.98)" },
        { 2, 15, L"Check Custom Date Format (3.99)" },
    };
    uint32_t known1 = 0, known2 = 0;
    for (const auto& b : kBits) {
        const uint32_t m = (b.mask == 1) ? m1 : m2;
        if (b.mask == 1) known1 |= (1u << b.bit); else known2 |= (1u << b.bit);
        if (m & (1u << b.bit)) out.emplace_back(b.text);
    }
    known1 |= (1u << 31);   // bit 31 mask 1 = "có cảnh báo trong mask 2" (không phải cảnh báo riêng)
    for (int b = 0; b < 32; ++b) {
        if ((m1 & (1u << b)) && !(known1 & (1u << b))) out.push_back(L"Enhanced mask 1 bit " + std::to_wstring(b));
        if ((m2 & (1u << b)) && !(known2 & (1u << b))) out.push_back(L"Enhanced mask 2 bit " + std::to_wstring(b));
    }
    return out;
}

// [2026-12-13 R60] MP65969-7 (Start Jet 15D): nên kiểm tra mức mực/dung môi (bit 3/4 của error mask) TRƯỚC khi gửi
// Start Jet; máy chỉ kiểm tra SAU khi đã ACK lệnh và nếu thấp thì huỷ khởi động (jet không chạy, không báo lỗi riêng).
std::wstring CheckJetStartBlockers(uint8_t pStatus, uint8_t jetState, uint32_t errorMask) {
    const bool ink = (errorMask & (1u << 3)) != 0, solvent = (errorMask & (1u << 4)) != 0;
    if (ink && solvent) return L"Mực và dung môi đều thấp/hết (Ink Low + Solvent Low) - máy sẽ không khởi động jet. Châm mực, dung môi / lắp hộp mới";
    if (ink) return L"Mực thấp/hết (Ink Low - 8900: Ink Cartridge Empty) - máy sẽ không khởi động jet. Châm mực / lắp hộp mực mới";
    if (solvent) return L"Dung môi thấp/hết (Solvent Low - 8900: Solvent Cartridge Empty) - máy sẽ không khởi động jet. Châm dung môi / lắp hộp dung môi mới";
    if (pStatus == 7) return L"Bình mực đã hết (Ink Tank Empty) - không khởi động được jet";
    if (pStatus == 10) return L"Bình dung môi đã hết (Solvent Tank Empty) - không khởi động được jet";
    if (pStatus != 0) return L"Máy còn lỗi chưa xoá: " + DecodePStatus(pStatus) + L" (P-STATUS " + std::to_wstring((int)pStatus) + L") - không khởi động được jet";
    if (jetState == 0x04) return L"Jet đang ở trạng thái lỗi (Fault) - xoá lỗi trên máy trước khi khởi động jet";
    return L"";
}

// [2026-12-13 R60] Cảnh báo 174D làm máy KHÔNG khởi động jet (xác nhận trên máy thật): mask 1 bit 24-29
// (không tìm thấy / không hợp lệ / hết hạn hộp mực - dung môi), mask 2 bit 0-1 (sai loại mực / dung môi).
std::wstring CheckJetStartEnhancedBlockers(uint32_t mask1, uint32_t mask2) {
    const uint32_t b1 = mask1 & kJetStartBlockEnh1, b2 = mask2 & kJetStartBlockEnh2;
    if (!b1 && !b2) return L"";
    return JoinList(DecodeEnhancedErrors(b1, b2), L", ") + L" - máy sẽ không khởi động jet. Kiểm tra / lắp đúng hộp mực, hộp dung môi";
}

// [2026-12-13 R60] Lý do máy TỪ CHỐI lệnh Start Jet (NAK, MP65969-7 C-STATUS 47-52) - tiếng Việt cho người vận hành.
std::wstring DescribeJetStartNak(uint8_t c) {
    switch (c) {
    case 0x2F: return L"máy báo mực thấp/hết (C-STATUS 47 Ink low) - châm mực / lắp hộp mực";
    case 0x30: return L"máy báo dung môi thấp/hết (C-STATUS 48 Solvent low) - châm dung môi / lắp hộp dung môi";
    case 0x31: return L"máy đang có lỗi (C-STATUS 49 Print fail) - xem lỗi trên màn hình máy";
    case 0x33: return L"không đo được pha (C-STATUS 51 Phase)";
    case 0x34: return L"không đo được time of flight (C-STATUS 52 Time of flight)";
    case 0x13: return L"jet đang chạy hoặc đang khởi động (C-STATUS 19 Jet not idle)";
    default:   return DecodeCStatus(c) + L" (C-STATUS " + std::to_wstring((int)c) + L")";
    }
}

std::wstring CheckPrintBlockers(uint8_t pStatus, uint8_t jetState, uint32_t errorMask) {
    if (pStatus == 7)  return L"Bình mực đã hết (Ink Tank Empty) - không thể in";
    if (pStatus == 10) return L"Bình dung môi đã hết (Solvent Tank Empty) - không thể in";
    if (pStatus != 0)  return L"Máy còn lỗi chưa xoá: " + DecodePStatus(pStatus) + L" (P-STATUS " + std::to_wstring((int)pStatus) + L")";
    if (jetState == 0x04) return L"Jet đang ở trạng thái lỗi (Fault) - chưa xoá lỗi";
    const uint32_t blk = errorMask & kBlockingWarningMask;
    if (blk) return L"Cảnh báo nghiêm trọng: " + JoinList(DecodeWarningMask(blk), L", ");
    return L"";
}
