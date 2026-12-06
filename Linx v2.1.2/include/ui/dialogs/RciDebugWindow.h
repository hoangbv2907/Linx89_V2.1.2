// [2026-12-04 R55] Debug RCI:
//  - RciDebugWindow::Show / Close : cửa sổ "Debug RCI – dữ liệu gửi/nhận" hiển thị trực tiếp (không chặn màn hình chính).
//    Hiện khi bật Debug trong ⚙ Cài đặt; đóng cửa sổ này = tắt Debug.
//  - RciDebugWindow::RunSavedViewer : hộp thoại đọc lại file rci_trace_YYYY-MM-DD.csv đã lưu.
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <functional>

namespace RciDebugWindow {
    // Tạo (hoặc đưa lên trước) cửa sổ trực tiếp. onUserClose: gọi khi người dùng tự đóng cửa sổ.
    void Show(HWND owner, std::function<void()> onUserClose);
    // Đóng cửa sổ (không gọi onUserClose).
    void Close();
    bool IsOpen();
    // Hộp thoại modal xem lại dữ liệu đã lưu theo ngày.
    void RunSavedViewer(HWND parent);
}
