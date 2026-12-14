#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>
#include "common/CommonTypes.h"
#include "common/CommonDefs.h"
//định nghĩa các kiểu dữ liệu Message
//Truyền dữ liệu giữa AppController ↔ UIManager
//Dùng trong message queue/event bus nội bộ
//Giúp hệ thống mở rộng và tách biệt logic (clean architecture)
//Đóng gói thông tin log gửi từ AppController tới MessageLogger.
struct LogMessage {
	std::wstring text;  //Nội dung log
    int level = 0; // 0=INFO, 1=WARNING, 2=ERROR, 3=DEBUG, 4=OK; có thể OR thêm kLogTech
};

// [2026-12-14 R61] Nhật ký: thông tin KỸ THUẬT (mã lệnh RCI, hex, gửi lại lệnh...) chỉ hiện trên ô nhật ký khi bật Debug RCI.
// level = mức (0..4) | kLogTech. File nhật ký sự kiện vẫn ghi cảnh báo/lỗi kỹ thuật (có tiền tố "[KT] ").
constexpr int kLogTech = 0x10;
inline bool LogIsTech(int level) { return (level & kLogTech) != 0; }
// Mức hiển thị (màu): theo biểu tượng đầu dòng để màu luôn khớp nội dung - ⚠️ = cảnh báo (vàng), ❌ ⛔ 🔴 = lỗi (đỏ).
inline int LogSeverity(const std::wstring& text, int level) {
    int sev = level & 0x0F;
    auto starts = [&](const wchar_t* p) { return text.rfind(p, 0) == 0; };
    if (starts(L"❌") || starts(L"⛔") || starts(L"🔴")) return 2;
    if (starts(L"⚠") && sev != 2) return 1;
    return sev;
}
inline bool LogVisible(int level, bool showTech) { return showTech || !LogIsTech(level); }
// Màu dùng chung cho ô nhật ký và ô cảnh báo: cảnh báo = chữ vàng đậm (in đậm), lỗi = đỏ.
constexpr COLORREF kLogWarnColor = RGB(204, 150, 0);
constexpr COLORREF kLogErrorColor = RGB(220, 20, 60);
//Truyền trạng thái máy in cho UI
struct PrinterStateMessage {
	PrinterState state;          // status/jetOn/printing...
	std::wstring statusText;     // chuỗi trạng thái hiển thị
	std::wstring jobContent;     // ✅ nội dung in
	int targetCount = 0;         // ✅ số lượng cài
	int printedCount = 0;        // ✅ số lượng đã in
};
//Truyền trạng thái kết nối mạng
struct ConnectionMessage {
	bool connected; //true=nối thành công, false=mất kết nối
	std::wstring ipAddress; //Địa chỉ IP của máy in
	int port;	//Cổng kết nối
};
//Cập nhật tiến trình in ấn
struct PrintProgressMessage {	
	int current;	//Số lượng đã in
	int total;	//Tổng số lượng cần in
};
//Truyền trạng thái nút bấm trên UI
struct ButtonStateMessage {
    PrinterState state;	//Yêu cầu UI cập nhật enable/disable các nút
};