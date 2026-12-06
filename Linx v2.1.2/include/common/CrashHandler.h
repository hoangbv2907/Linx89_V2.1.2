// [2026-12-06 R56] Bắt lỗi nặng (truy cập sai bộ nhớ, std::terminate...) trước khi chương trình tắt:
//   - ghi file dump %LOCALAPPDATA%\LinxController\logs\crash_YYYYMMDD_HHMMSS.dmp (mở bằng Visual Studio / WinDbg)
//   - ghi 1 dòng mô tả vào crash_YYYYMMDD_HHMMSS.txt (mã lỗi, địa chỉ, luồng)
// Không gọi lại vào AppController/PrinterModel trong lúc sập (có thể đang giữ khoá -> treo);
// tiến độ in đã được lưu định kỳ mỗi 2 s khi đang in (R56) nên mất tối đa ~2 s dữ liệu.
#pragma once

namespace crash {
    // Gọi 1 lần ở đầu wWinMain.
    void Install();
}
