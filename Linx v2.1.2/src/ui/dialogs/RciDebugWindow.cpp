// [2026-12-04 R55] Cửa sổ Debug RCI (trực tiếp) + hộp thoại đọc lại dữ liệu đã lưu.
#include "ui/dialogs/RciDebugWindow.h"
#include "debug/RciTrace.h"
#include "settings/AppPaths.h"
#include <shellapi.h>
#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

namespace {

std::wstring GetText(HWND h) {
    int n = GetWindowTextLengthW(h);
    std::wstring s(n + 1, L'\0');
    GetWindowTextW(h, &s[0], n + 1);
    s.resize(n);
    return s;
}

void CopyText(HWND owner, const std::wstring& text) {
    if (!OpenClipboard(owner)) return;
    EmptyClipboard();
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, (text.size() + 1) * sizeof(wchar_t));
    if (g) {
        memcpy(GlobalLock(g), text.c_str(), (text.size() + 1) * sizeof(wchar_t));
        GlobalUnlock(g);
        if (!SetClipboardData(CF_UNICODETEXT, g)) GlobalFree(g);
    }
    CloseClipboard();
}

HFONT MakeFont(int dpi, const wchar_t* face, int pt) {
    LOGFONTW lf{};
    lf.lfHeight = -MulDiv(pt, dpi, 72);
    lf.lfWeight = FW_NORMAL;
    lf.lfCharSet = DEFAULT_CHARSET;
    wcscpy_s(lf.lfFaceName, face);
    return CreateFontIndirectW(&lf);
}

std::wstring Lower(std::wstring s) {
    for (auto& c : s) c = (wchar_t)towlower(c);
    return s;
}

// ============================================================
// Cửa sổ trực tiếp
// ============================================================
enum {
    IDC_DW_TEXT = 6101, IDC_DW_PAUSE, IDC_DW_CLEAR, IDC_DW_COPY, IDC_DW_FOLDER, IDC_DW_AUTO, IDC_DW_STATUS
};
constexpr UINT_PTR kTimerId = 1;
constexpr size_t kMaxChars = 1500000;   // quá thì cắt bớt nửa đầu

struct Live {
    HWND hwnd = nullptr, hText = nullptr, hPause = nullptr, hClear = nullptr, hCopy = nullptr, hFolder = nullptr,
        hAuto = nullptr, hStatus = nullptr;
    HFONT ui = nullptr, mono = nullptr;
    int dpi = 96;
    uint64_t lastSeq = 0;
    size_t shownLines = 0;
    bool paused = false;
    bool closingByCode = false;
    std::function<void()> onUserClose;
};
Live g_live;

int S(int v) { return MulDiv(v, g_live.dpi, 96); }

void LayoutLive() {
    RECT rc{};
    GetClientRect(g_live.hwnd, &rc);
    const int W = rc.right, H = rc.bottom;
    const int bh = S(28), y = S(8);
    int x = S(8);
    MoveWindow(g_live.hPause, x, y, S(100), bh, TRUE); x += S(106);
    MoveWindow(g_live.hClear, x, y, S(100), bh, TRUE); x += S(106);
    MoveWindow(g_live.hCopy, x, y, S(100), bh, TRUE); x += S(106);
    MoveWindow(g_live.hFolder, x, y, S(110), bh, TRUE); x += S(120);
    MoveWindow(g_live.hAuto, x, y + S(4), S(120), S(20), TRUE);
    const int top = y + bh + S(6);
    MoveWindow(g_live.hText, S(8), top, W - S(16), H - top - S(30), TRUE);
    MoveWindow(g_live.hStatus, S(8), H - S(24), W - S(16), S(20), TRUE);
}

void UpdateStatus() {
    std::wstring s = g_live.paused ? L"TẠM DỪNG hiển thị (vẫn ghi file)" : L"Đang ghi";
    s += L"  —  " + std::to_wstring(g_live.shownLines) + L" dòng trên màn hình, bỏ qua " +
        std::to_wstring(RciTrace::Instance().SuppressedCount()) +
        L" lần hỏi định kỳ không đổi.  Lưu tại: logs\\rci_trace_<ngày>.csv";
    SetWindowTextW(g_live.hStatus, s.c_str());
}

void AppendText(HWND edit, const std::wstring& add, bool autoScroll) {
    const int firstVisible = (int)SendMessageW(edit, EM_GETFIRSTVISIBLELINE, 0, 0);
    DWORD selA = 0, selB = 0;
    SendMessageW(edit, EM_GETSEL, (WPARAM)&selA, (LPARAM)&selB);
    SendMessageW(edit, WM_SETREDRAW, FALSE, 0);
    int len = GetWindowTextLengthW(edit);
    if ((size_t)len + add.size() > kMaxChars) {      // cắt nửa đầu (theo dòng)
        int cutLine = (int)SendMessageW(edit, EM_LINEFROMCHAR, len / 2, 0);
        int cut = (int)SendMessageW(edit, EM_LINEINDEX, cutLine, 0);
        SendMessageW(edit, EM_SETSEL, 0, cut);
        SendMessageW(edit, EM_REPLACESEL, FALSE, (LPARAM)L"[... đã cắt bớt phần cũ trên màn hình; dữ liệu đầy đủ trong file ...]\r\n");
        len = GetWindowTextLengthW(edit);
    }
    SendMessageW(edit, EM_SETSEL, len, len);
    SendMessageW(edit, EM_REPLACESEL, FALSE, (LPARAM)add.c_str());
    SendMessageW(edit, EM_SETSEL, selA, selB);   // giữ vùng người dùng đang bôi đen
    SendMessageW(edit, WM_SETREDRAW, TRUE, 0);
    // [2026-12-06 R58] Cuộn SAU khi bật vẽ lại: trong lúc WM_SETREDRAW = FALSE ô Edit không tính lại vị trí cuộn, và
    // EM_SCROLLCARET phụ thuộc con trỏ soạn thảo (không chạy khi ô không có focus) -> trước đây "Tự cuộn xuống" không có tác dụng.
    if (autoScroll) {
        SendMessageW(edit, WM_VSCROLL, SB_BOTTOM, 0);
    } else {   // giữ nguyên vị trí người dùng đang đọc
        const int now = (int)SendMessageW(edit, EM_GETFIRSTVISIBLELINE, 0, 0);
        if (now != firstVisible) SendMessageW(edit, EM_LINESCROLL, 0, firstVisible - now);
    }
    InvalidateRect(edit, nullptr, TRUE);
}

void PullNew() {
    if (g_live.paused) { UpdateStatus(); return; }
    auto entries = RciTrace::Instance().Since(g_live.lastSeq);
    if (!entries.empty()) {
        std::wstring add;
        for (const auto& e : entries) {
            add += RciTrace::FormatLine(e) + L"\r\n";
            g_live.lastSeq = e.seq;
            ++g_live.shownLines;
        }
        AppendText(g_live.hText, add, SendMessageW(g_live.hAuto, BM_GETCHECK, 0, 0) == BST_CHECKED);
    }
    UpdateStatus();
}

LRESULT CALLBACK LiveProc(HWND hwnd, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_TIMER:
        if (w == kTimerId) PullNew();
        return 0;
    case WM_SIZE:
        if (g_live.hText) LayoutLive();
        return 0;
    case WM_GETMINMAXINFO: {
        auto* mm = reinterpret_cast<MINMAXINFO*>(l);
        mm->ptMinTrackSize.x = S(640);
        mm->ptMinTrackSize.y = S(300);
        return 0;
    }
    case WM_COMMAND:
        switch (LOWORD(w)) {
        case IDC_DW_PAUSE:
            g_live.paused = !g_live.paused;
            SetWindowTextW(g_live.hPause, g_live.paused ? L"Tiếp tục" : L"Tạm dừng");
            PullNew();
            break;
        case IDC_DW_CLEAR:
            SetWindowTextW(g_live.hText, L"");
            g_live.shownLines = 0;
            UpdateStatus();
            break;
        case IDC_DW_COPY:
            CopyText(hwnd, GetText(g_live.hText));
            break;
        case IDC_DW_FOLDER:
            ShellExecuteW(hwnd, L"open", LinxLogDir().wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            break;
        }
        return 0;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY: {
        KillTimer(hwnd, kTimerId);
        auto cb = g_live.closingByCode ? std::function<void()>() : g_live.onUserClose;
        if (g_live.ui) DeleteObject(g_live.ui);
        if (g_live.mono) DeleteObject(g_live.mono);
        g_live = Live{};
        if (cb) cb();   // người dùng tự đóng -> tắt Debug
        return 0;
    }
    }
    return DefWindowProcW(hwnd, m, w, l);
}

HWND MakeChild(HWND parent, const wchar_t* cls, const wchar_t* text, DWORD style, int id, HFONT font, DWORD ex = 0) {
    HWND c = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, parent,
        (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
    SendMessageW(c, WM_SETFONT, (WPARAM)font, TRUE);
    return c;
}

// ============================================================
// Hộp thoại xem lại dữ liệu đã lưu
// ============================================================
enum {
    IDC_SV_DAY = 6201, IDC_SV_KEY, IDC_SV_ERR, IDC_SV_TX, IDC_SV_TEXT, IDC_SV_COUNT, IDC_SV_COPY, IDC_SV_FOLDER, IDC_SV_CLOSE
};

struct Viewer {
    bool done = false;
    HWND hDay = nullptr, hKey = nullptr, hErr = nullptr, hText = nullptr, hCount = nullptr;
    std::vector<RciTrace::Entry> loaded;
};

void ViewerFilter(Viewer* v) {
    const std::wstring key = Lower(GetText(v->hKey));
    const bool errOnly = SendMessageW(v->hErr, BM_GETCHECK, 0, 0) == BST_CHECKED;
    std::wstring text;
    size_t shown = 0;
    // TX và RX của cùng giao dịch luôn đi cặp: lọc theo cặp để không mất khung gửi khi lọc lỗi.
    for (size_t i = 0; i < v->loaded.size(); ++i) {
        const auto& e = v->loaded[i];
        const RciTrace::Entry* rx = nullptr;
        if (e.tx && e.bytes > 0 && i + 1 < v->loaded.size() && !v->loaded[i + 1].tx) rx = &v->loaded[i + 1];
        auto match = [&](const RciTrace::Entry& x) {
            return key.empty() || Lower(RciTrace::FormatLine(x)).find(key) != std::wstring::npos;
        };
        bool ok = match(e) || (rx && match(*rx));
        if (errOnly) {
            const RciTrace::Entry& r = rx ? *rx : e;
            ok = ok && (r.note.find(L"NAK") != std::wstring::npos || r.note.find(L"LỖI") != std::wstring::npos);
        }
        if (ok) {
            text += RciTrace::FormatLine(e) + L"\r\n"; ++shown;
            if (rx) { text += RciTrace::FormatLine(*rx) + L"\r\n"; ++shown; }
        }
        if (rx) ++i;
    }
    if (v->loaded.empty()) text = L"(Chưa có dữ liệu Debug nào được lưu cho ngày này)";
    SetWindowTextW(v->hText, text.c_str());
    std::wstring c = std::to_wstring(shown) + L" / " + std::to_wstring(v->loaded.size()) + L" dòng";
    SetWindowTextW(v->hCount, c.c_str());
}

void ViewerLoad(Viewer* v) {
    const int i = (int)SendMessageW(v->hDay, CB_GETCURSEL, 0, 0);
    v->loaded.clear();
    if (i >= 0) {
        wchar_t buf[32] = { 0 };
        SendMessageW(v->hDay, CB_GETLBTEXT, i, (LPARAM)buf);
        v->loaded = RciTrace::LoadDay(buf);
    }
    ViewerFilter(v);
}

LRESULT CALLBACK ViewerProc(HWND hwnd, UINT m, WPARAM w, LPARAM l) {
    auto* v = reinterpret_cast<Viewer*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (m) {
    case WM_COMMAND: {
        if (!v) break;
        const int id = LOWORD(w), code = HIWORD(w);
        if (id == IDC_SV_DAY && code == CBN_SELCHANGE) ViewerLoad(v);
        else if (id == IDC_SV_KEY && code == EN_CHANGE) ViewerFilter(v);
        else if (id == IDC_SV_ERR) ViewerFilter(v);
        else if (id == IDC_SV_COPY) CopyText(hwnd, GetText(v->hText));
        else if (id == IDC_SV_FOLDER) ShellExecuteW(hwnd, L"open", LinxLogDir().wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        else if (id == IDC_SV_CLOSE || id == IDCANCEL) { v->done = true; DestroyWindow(hwnd); }
        return 0;
    }
    case WM_CLOSE:
        if (v) v->done = true;
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        if (v) v->done = true;
        return 0;
    }
    return DefWindowProcW(hwnd, m, w, l);
}

} // namespace

void RciDebugWindow::Show(HWND owner, std::function<void()> onUserClose) {
    if (g_live.hwnd) {
        g_live.onUserClose = std::move(onUserClose);
        ShowWindow(g_live.hwnd, SW_SHOWNORMAL);
        SetForegroundWindow(g_live.hwnd);
        return;
    }
    static bool registered = false;
    HINSTANCE inst = GetModuleHandleW(nullptr);
    if (!registered) {
        WNDCLASSW wc{};
        wc.lpfnWndProc = LiveProc;
        wc.hInstance = inst;
        wc.lpszClassName = L"LinxRciDebugWindow";
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        wc.hIcon = LoadIcon(nullptr, IDI_INFORMATION);
        if (!RegisterClassW(&wc)) return;
        registered = true;
    }
    g_live.dpi = owner ? (int)GetDpiForWindow(owner) : 96;
    g_live.onUserClose = std::move(onUserClose);
    g_live.ui = MakeFont(g_live.dpi, L"Segoe UI", 9);
    g_live.mono = MakeFont(g_live.dpi, L"Consolas", 9);

    // Đặt bên phải cửa sổ chính (nếu đủ chỗ), nếu không thì chồng lên.
    RECT pr{ 100, 100, 600, 600 };
    if (owner) GetWindowRect(owner, &pr);
    const int w = S(820), h = S(520);
    HMONITOR mon = MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{ sizeof(mi) };
    GetMonitorInfoW(mon, &mi);
    int x = pr.right + S(4), y = pr.top;
    if (x + w > mi.rcWork.right) x = (std::max)((LONG)mi.rcWork.left, mi.rcWork.right - w);
    if (y + h > mi.rcWork.bottom) y = (std::max)((LONG)mi.rcWork.top, mi.rcWork.bottom - h);

    HWND hwnd = CreateWindowExW(0, L"LinxRciDebugWindow", L"Debug RCI – dữ liệu gửi/nhận",
        WS_OVERLAPPEDWINDOW, x, y, w, h, owner, nullptr, inst, nullptr);
    if (!hwnd) {
        DeleteObject(g_live.ui); DeleteObject(g_live.mono);
        g_live = Live{};
        return;
    }
    g_live.hwnd = hwnd;
    g_live.hPause = MakeChild(hwnd, L"BUTTON", L"Tạm dừng", WS_TABSTOP | BS_PUSHBUTTON, IDC_DW_PAUSE, g_live.ui);
    g_live.hClear = MakeChild(hwnd, L"BUTTON", L"Xóa màn hình", WS_TABSTOP | BS_PUSHBUTTON, IDC_DW_CLEAR, g_live.ui);
    g_live.hCopy = MakeChild(hwnd, L"BUTTON", L"Sao chép", WS_TABSTOP | BS_PUSHBUTTON, IDC_DW_COPY, g_live.ui);
    g_live.hFolder = MakeChild(hwnd, L"BUTTON", L"Mở thư mục", WS_TABSTOP | BS_PUSHBUTTON, IDC_DW_FOLDER, g_live.ui);
    g_live.hAuto = MakeChild(hwnd, L"BUTTON", L"Tự cuộn xuống", WS_TABSTOP | BS_AUTOCHECKBOX, IDC_DW_AUTO, g_live.ui);
    SendMessageW(g_live.hAuto, BM_SETCHECK, BST_CHECKED, 0);
    g_live.hText = MakeChild(hwnd, L"EDIT", L"", WS_BORDER | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_READONLY |
        ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_NOHIDESEL, IDC_DW_TEXT, g_live.mono);
    SendMessageW(g_live.hText, EM_SETLIMITTEXT, 0, 0);
    g_live.hStatus = MakeChild(hwnd, L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS, IDC_DW_STATUS, g_live.ui);
    LayoutLive();

    // Hiện cả những dòng đã ghi trước khi mở cửa sổ (vd lúc vừa bật trong Cài đặt).
    g_live.lastSeq = 0;
    PullNew();
    SetTimer(hwnd, kTimerId, 200, nullptr);
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    UpdateWindow(hwnd);
}

void RciDebugWindow::Close() {
    if (!g_live.hwnd) return;
    g_live.closingByCode = true;
    DestroyWindow(g_live.hwnd);
}

bool RciDebugWindow::IsOpen() { return g_live.hwnd != nullptr; }

void RciDebugWindow::RunSavedViewer(HWND parent) {
    static bool registered = false;
    HINSTANCE inst = GetModuleHandleW(nullptr);
    if (!registered) {
        WNDCLASSW wc{};
        wc.lpfnWndProc = ViewerProc;
        wc.hInstance = inst;
        wc.lpszClassName = L"LinxRciTraceViewer";
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        if (!RegisterClassW(&wc)) return;
        registered = true;
    }
    Viewer v;
    const int dpi = parent ? (int)GetDpiForWindow(parent) : 96;
    auto Sd = [dpi](int x) { return MulDiv(x, dpi, 96); };
    HFONT ui = MakeFont(dpi, L"Segoe UI", 9), mono = MakeFont(dpi, L"Consolas", 9);

    RECT rc{ 0, 0, Sd(860), Sd(540) };
    const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    AdjustWindowRectExForDpi(&rc, style, FALSE, WS_EX_DLGMODALFRAME, dpi);
    HWND hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"LinxRciTraceViewer", L"Xem lại dữ liệu Debug RCI đã lưu", style,
        CW_USEDEFAULT, CW_USEDEFAULT, rc.right - rc.left, rc.bottom - rc.top, parent, nullptr, inst, nullptr);
    if (!hwnd) { DeleteObject(ui); DeleteObject(mono); return; }
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)&v);

    auto mk = [&](const wchar_t* cls, const wchar_t* text, DWORD sty, int x, int y, int w, int h, int id, HFONT f) {
        HWND c = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | sty, Sd(x), Sd(y), Sd(w), Sd(h), hwnd,
            (HMENU)(INT_PTR)id, inst, nullptr);
        SendMessageW(c, WM_SETFONT, (WPARAM)f, TRUE);
        return c;
    };
    mk(L"STATIC", L"Ngày:", 0, 12, 15, 40, 20, 0, ui);
    v.hDay = mk(L"COMBOBOX", L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, 55, 11, 120, 300, IDC_SV_DAY, ui);
    mk(L"STATIC", L"Từ khoá (tên lệnh, hex, ACK/NAK...):", 0, 190, 15, 215, 20, 0, ui);
    v.hKey = mk(L"EDIT", L"", WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, 405, 11, 250, 23, IDC_SV_KEY, ui);
    v.hErr = mk(L"BUTTON", L"Chỉ hiện lỗi (NAK / timeout)", WS_TABSTOP | BS_AUTOCHECKBOX, 670, 13, 180, 20, IDC_SV_ERR, ui);
    v.hText = mk(L"EDIT", L"", WS_BORDER | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | ES_AUTOHSCROLL,
        12, 44, 836, 444, IDC_SV_TEXT, mono);
    SendMessageW(v.hText, EM_SETLIMITTEXT, 0, 0);
    v.hCount = mk(L"STATIC", L"", 0, 12, 502, 300, 20, IDC_SV_COUNT, ui);
    mk(L"BUTTON", L"Sao chép", WS_TABSTOP | BS_PUSHBUTTON, 498, 498, 110, 28, IDC_SV_COPY, ui);
    mk(L"BUTTON", L"Mở thư mục", WS_TABSTOP | BS_PUSHBUTTON, 618, 498, 110, 28, IDC_SV_FOLDER, ui);
    mk(L"BUTTON", L"Đóng", WS_TABSTOP | BS_PUSHBUTTON, 738, 498, 110, 28, IDC_SV_CLOSE, ui);

    for (const auto& d : RciTrace::ListDays()) SendMessageW(v.hDay, CB_ADDSTRING, 0, (LPARAM)d.c_str());
    // ListDays đã sắp mới nhất trước; combo không sắp xếp nên giữ nguyên thứ tự
    if (SendMessageW(v.hDay, CB_GETCOUNT, 0, 0) > 0) SendMessageW(v.hDay, CB_SETCURSEL, 0, 0);
    ViewerLoad(&v);
    if (v.loaded.empty() && SendMessageW(v.hDay, CB_GETCOUNT, 0, 0) == 0)
        SetWindowTextW(v.hText, L"(Chưa có dữ liệu Debug nào được lưu. Bật Debug trong ⚙ Cài đặt › Debug để ghi.)");

    RECT pr{}, wr{};
    if (parent && GetWindowRect(parent, &pr) && GetWindowRect(hwnd, &wr))
        SetWindowPos(hwnd, nullptr, pr.left + ((pr.right - pr.left) - (wr.right - wr.left)) / 2,
            pr.top + ((pr.bottom - pr.top) - (wr.bottom - wr.top)) / 2, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
    if (parent) EnableWindow(parent, FALSE);
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    MSG msg;
    while (!v.done) {
        const BOOL r = GetMessageW(&msg, nullptr, 0, 0);
        if (r == 0) { PostQuitMessage((int)msg.wParam); break; }
        if (r < 0) break;
        if (!IsDialogMessageW(hwnd, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
    if (parent) { EnableWindow(parent, TRUE); SetForegroundWindow(parent); }
    if (IsWindow(hwnd)) DestroyWindow(hwnd);
    DeleteObject(ui);
    DeleteObject(mono);
}
