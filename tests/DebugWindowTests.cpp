// [2026-12-06 R58] Test cửa sổ Debug RCI: "Tự cuộn xuống".
//  - Bật: dữ liệu mới -> dòng cuối PHẢI hiện trong ô văn bản (cửa sổ mở không kích hoạt, ô văn bản không có focus).
//  - Tắt: người dùng đang đọc ở đầu -> dữ liệu mới KHÔNG được kéo màn hình đi.
//  - Bật lại: dòng cuối hiện ngay ở lần cập nhật tới.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <vector>
#include "debug/RciTrace.h"
#include "rci/RciClient.h"
#include "ui/dialogs/RciDebugWindow.h"

static int g_fail = 0, g_run = 0;
#define CHECK(cond) do { ++g_run; if (!(cond)) { ++g_fail; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

static void PumpFor(int ms) {
    const DWORD end = GetTickCount() + ms;
    MSG m;
    while ((int)(end - GetTickCount()) > 0) {
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
        Sleep(10);
    }
}
static void AddLines(int n) {
    // 0x11 (Start Print) không phải lệnh hỏi định kỳ -> luôn được ghi
    const auto tx = RciClient::BuildFrame(0x11);
    for (int i = 0; i < n; ++i) RciTrace::Instance().Record(tx, {}, false, 1);
}
// dòng cuối (có chữ) có nằm trong vùng hiển thị của ô văn bản không
static bool LastLineVisible(HWND edit) {
    const int lines = (int)SendMessageW(edit, EM_GETLINECOUNT, 0, 0);
    if (lines < 2) return false;
    const int idx = (int)SendMessageW(edit, EM_LINEINDEX, lines - 2, 0);   // dòng cuối là dòng trống sau "\r\n"
    const LRESULT pos = SendMessageW(edit, EM_POSFROMCHAR, idx, 0);
    if (pos == -1) return false;
    RECT rc{};
    SendMessageW(edit, EM_GETRECT, 0, (LPARAM)&rc);
    const int y = (short)HIWORD(pos);
    return y >= rc.top && y < rc.bottom;
}
static int FirstVisible(HWND edit) { return (int)SendMessageW(edit, EM_GETFIRSTVISIBLELINE, 0, 0); }

int main() {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    RciTrace::Instance().SetEnabled(true);
    AddLines(5);
    RciDebugWindow::Show(nullptr, nullptr);
    HWND w = FindWindowW(L"LinxRciDebugWindow", nullptr);
    CHECK(w != nullptr);
    if (!w) { std::printf("DebugWindowTests: %d checks, %d failed\n", g_run, g_fail); return 1; }
    HWND edit = GetDlgItem(w, 6101), autoBox = GetDlgItem(w, 6106);
    CHECK(edit && autoBox);
    CHECK(SendMessageW(autoBox, BM_GETCHECK, 0, 0) == BST_CHECKED);
    CHECK(GetFocus() != edit);
    PumpFor(400);

    // 1) Tự cuộn BẬT: nhiều dòng hơn màn hình, qua vài lượt cập nhật (timer 200 ms)
    for (int k = 0; k < 4; ++k) { AddLines(60); PumpFor(350); }
    CHECK(FirstVisible(edit) > 0);
    CHECK(LastLineVisible(edit));

    // 2) Người dùng bấm vào ô văn bản (có focus) - vẫn phải tự cuộn
    SetFocus(edit);
    AddLines(60); PumpFor(400);
    CHECK(LastLineVisible(edit));

    // 3) Tự cuộn TẮT: người dùng cuộn lên đầu để đọc -> dữ liệu mới không kéo màn hình đi
    SendMessageW(autoBox, BM_SETCHECK, BST_UNCHECKED, 0);
    SendMessageW(edit, WM_VSCROLL, SB_TOP, 0);
    PumpFor(100);
    CHECK(FirstVisible(edit) == 0);
    for (int k = 0; k < 3; ++k) { AddLines(40); PumpFor(350); }
    CHECK(FirstVisible(edit) == 0);
    CHECK(!LastLineVisible(edit));

    // 4) Bật lại: lần cập nhật kế tiếp đưa về cuối
    SendMessageW(autoBox, BM_SETCHECK, BST_CHECKED, 0);
    AddLines(3); PumpFor(400);
    CHECK(LastLineVisible(edit));

    RciDebugWindow::Close();
    PumpFor(100);
    RciTrace::Instance().SetEnabled(false);
    std::printf("DebugWindowTests: %d checks, %d failed\n", g_run, g_fail);
    return g_fail ? 1 : 0;
}
