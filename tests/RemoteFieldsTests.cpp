// [2026-12-14 R62] Bản tin có nhiều remote field (tối đa 4): mỗi trường một dòng nhập, gửi tất cả trong MỘT lệnh 158D,
// trường trống = khoảng trắng, > 4 trường -> chặn, in tiếp chỉ khi mọi trường giống nhau.
//   U*  tiện ích nối / tách / so sánh nội dung nhiều trường; bố cục 1..4 dòng
//   M1  bản tin 2 trường: 1 lệnh 158D, 2 cặp, đệm đúng độ dài          M2  trường trống -> khoảng trắng
//   M3  bản tin 4 trường                                                M4  bản tin 5 trường -> chặn, không gửi gì
//   M5  một trường quá dài -> chặn, báo tên trường                      M6  bản tin không có trường -> vẫn in, không 158D
//   M7  in tiếp khi mọi trường giống; lượt mới khi một trường khác      M8  nút Upload gửi mọi trường
//   M9  chọn bản tin -> danh sách trường + log liệt kê                  M10 nội dung cũ (1 chuỗi) -> trường 1
//   M11 dữ liệu nhiều trường hơn bản tin -> chặn
#include "LinxSim.h"
#include <cstdio>
#include <optional>
#include "controller/AppController.h"
#include "controller/PrintPersistData.h"
#include "controller/PrintPersistStorage.h"
#include "ui/UILayout.h"

bool PrintPersistStorage::Save(const PrintPersistData&) { return true; }
std::optional<PrintPersistData> PrintPersistStorage::Load() { return std::nullopt; }

static int g_fail = 0, g_run = 0;
#define CHECK(cond) do { ++g_run; if (!(cond)) { ++g_fail; \
    std::printf("     FAIL dong %d: %s\n", __LINE__, #cond); } } while (0)

struct Seen { std::vector<PrinterState> states; std::vector<std::wstring> logs; } g;
static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_APP_LOG: { auto* p = (LogMessage*)w; g.logs.push_back(p->text); delete p; return 0; }
    case WM_APP_PRINTER_UPDATE: {
        auto* p = (PrinterStateMessage*)w;
        PrinterState s = p->state; s.targetCount = p->targetCount; s.printedCount = p->printedCount;
        g.states.push_back(s); delete p; return 0;
    }
    case WM_APP_CONNECTION_UPDATE: { delete (ConnectionMessage*)w; return 0; }
    case WM_APP_BUTTON_STATE: { delete (ButtonStateMessage*)w; return 0; }
    }
    return DefWindowProc(h, m, w, l);
}
static void Pump() { MSG msg; while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessage(&msg); } }
template <class P> static bool PumpUntil(P pred, int timeoutMs) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    for (;;) { Pump(); if (pred()) return true; if (std::chrono::steady_clock::now() >= end) return false; Sleep(5); }
}
static void PumpFor(int ms) { PumpUntil([] { return false; }, ms); }
static int LogsSince(size_t mark, const std::wstring& sub) {
    int n = 0; for (size_t i = mark; i < g.logs.size(); ++i) if (g.logs[i].find(sub) != std::wstring::npos) ++n; return n;
}
static bool LastStatus(PrinterStateType t) { return !g.states.empty() && g.states.back().status == t; }
static int Printed() { return g.states.empty() ? -1 : (int)g.states.back().printedCount; }
static std::string Val(LinxSim& sim, const char* name) {
    return sim.With([&](LinxSim& s) { auto it = s.fieldValues.find(name); return it == s.fieldValues.end() ? std::string("<none>") : it->second; });
}
static int Pairs(LinxSim& sim) { return sim.With([](LinxSim& s) { return s.last158Pairs; }); }
static void ResetValues(LinxSim& sim) { sim.With([](LinxSim& s) { s.fieldValues.clear(); s.last158Pairs = 0; return 0; }); }
static int Wd(const RECT& r) { return r.right - r.left; }
static bool Overlap(const RECT& a, const RECT& b) { return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom; }

static void TestHelpers() {
    const std::wstring j = JoinFieldValues({ L"AB", L"", L"XYZ" });
    CHECK(SplitFieldValues(j).size() == 3 && SplitFieldValues(j)[2] == L"XYZ" && SplitFieldValues(j)[1].empty());
    CHECK(SplitFieldValues(L"HELLO").size() == 1 && SplitFieldValues(L"").size() == 1);           // nội dung cũ = 1 trường
    CHECK(SameFieldValues(JoinFieldValues({ L"AB   ", L"X" }), JoinFieldValues({ L"AB", L"X  " })));  // bỏ khoảng trắng đệm
    CHECK(SameFieldValues(L"AB", JoinFieldValues({ L"AB", L"" })));                                // trường trống cuối không tính
    CHECK(!SameFieldValues(JoinFieldValues({ L"AB", L"X" }), JoinFieldValues({ L"AB", L"Y" })));
    CHECK(DescribeFieldValues(JoinFieldValues({ L"A", L"B" })) == L"A | B");
}

static void TestLayoutRows() {
    const int dpis[] = { 96, 144, 192 };
    const int sizes[][2] = { {520, 590}, {640, 700}, {1280, 720} };
    for (int d : dpis) for (auto& sz : sizes) for (int rows = 1; rows <= 4; ++rows) {
        const int W = MulDiv(sz[0], d, 96), H = MulDiv(sz[1], d, 96);
        const UiRects u = ComputeLayout(W, H, d, rows);
        bool ok = true;
        for (int i = 0; i < rows; ++i) {
            const RECT* rr[] = { &u.fieldLbl[i], &u.fieldEdit[i], &u.fieldCnt[i] };
            for (const RECT* r : rr) {
                if (Wd(*r) <= 0 || r->top < u.content.top || r->bottom > u.content.bottom) ok = false;   // nằm trong khung dữ liệu
                if (Overlap(*r, u.upload) || Overlap(*r, u.download) || Overlap(*r, u.fieldInfo) || Overlap(*r, u.lblContent)) ok = false;
            }
            if (Overlap(u.fieldLbl[i], u.fieldEdit[i]) || Overlap(u.fieldEdit[i], u.fieldCnt[i])) ok = false;
            if (i > 0 && Overlap(u.fieldEdit[i - 1], u.fieldEdit[i])) ok = false;
        }
        // các hàng bên dưới dịch đúng, ô nhật ký vẫn còn chỗ và nằm trong cửa sổ
        if (u.fieldInfo.top < u.content.bottom || u.message.top < u.fieldInfo.bottom) ok = false;
        if (u.log.bottom > H || u.log.bottom - u.log.top < MulDiv(60, d, 96)) ok = false;
        if (!ok) std::printf("  bo cuc %d dong @%dx%d/%d sai\n", rows, sz[0], sz[1], d);
        CHECK(ok);
    }
    const UiRects a = ComputeLayout(520, 640, 96, 1), b = ComputeLayout(520, 640, 96, 2), c = ComputeLayout(520, 640, 96, 4);
    CHECK(a.start.top == b.start.top && a.message.top == b.message.top);                    // 1-2 dòng: giữ nguyên bố cục cũ
    CHECK(c.start.top - a.start.top == 60 && c.log.top - a.log.top == 60);                  // 4 dòng: dịch 60, nhật ký co lại
}

int main() {
    SetConsoleOutputCP(CP_UTF8);
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    TestHelpers();
    TestLayoutRows();

    WNDCLASSW wc{}; wc.lpfnWndProc = Proc; wc.hInstance = GetModuleHandle(nullptr); wc.lpszClassName = L"LinxRemoteFieldsWnd";
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowExW(0, L"LinxRemoteFieldsWnd", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, nullptr);

    LinxSim sim;
    FakePrinter fp;
    fp.handler = [&](uint8_t cmd, const Bytes& f) { return sim.Handle(cmd, f); };
    if (!fp.Start(kRciDefaultPort)) { std::printf("KHONG CHAY DUOC: cong %d dang bi chiem\n", (int)kRciDefaultPort); return 2; }
    sim.With([](LinxSim& s) {
        s.jetState = 0; s.printState = 2;
        s.fieldDefs = { { "RemoteField1", 5 }, { "RemoteField2", 8 }, { "RemoteField3", 3 }, { "RemoteField4", 4 }, { "RemoteField5", 2 } };
        s.msgList = { "MSG1", "MSG2", "MSG3", "MSG0" };
        s.msgFields = { { "MSG1", { 0, 1 } }, { "MSG2", { 0, 1, 2, 3 } }, { "MSG3", { 0, 1, 2, 3, 4 } } };
        return 0; });
    {
        AppController ctrl(hwnd);
        ctrl.SetLastIp(L"127.0.0.1");
        ctrl.SetAutoReconnectAllowed(true);
        ctrl.SetPrintMessageName("MSG1");
        ctrl.StartWorkerThread();
        ctrl.Connect(L"127.0.0.1");
        CHECK(PumpUntil([&] { return ctrl.IsConnected(); }, 8000));
        PumpUntil([] { return LastStatus(PrinterStateType::Ready); }, 4000);
        ctrl.SetCount(10);
        PumpFor(800);

        std::printf("== M9: chon ban tin MSG1 (2 truong) ==\n");
        size_t ml = g.logs.size();
        ctrl.SelectMessage(L"MSG1");
        const bool listed = PumpUntil([] { return !g.states.empty() && g.states.back().remoteFieldsKnown && g.states.back().remoteFields.size() == 2; }, 3000);
        PumpFor(300);
        CHECK(listed && g.states.back().remoteFields[1].name == L"RemoteField2" && g.states.back().remoteFields[1].maxChars == 8);
        CHECK(LogsSince(ml, L"2 trường: RemoteField1 (5), RemoteField2 (8)") == 1);

        std::printf("== M1/M2: IN voi 2 truong (truong 2 trong) ==\n");
        ResetValues(sim);
        size_t mk = sim.CmdCount(); ml = g.logs.size();
        ctrl.StartPrinting(JoinFieldValues({ L"AB", L"" }), 10);
        CHECK(PumpUntil([&] { return sim.CountSince(mk, 0x11) == 1; }, 5000));
        CHECK(sim.CountSince(mk, 0x9E) == 1 && Pairs(sim) == 2);                       // MỘT lệnh 158D, 2 cặp
        CHECK(Val(sim, "RemoteField1") == "AB   " && Val(sim, "RemoteField2") == "        ");   // trống -> 8 khoảng trắng
        PumpUntil([] { return LastStatus(PrinterStateType::Printing); }, 3000);
        for (int i = 0; i < 4; ++i) { sim.Trigger(1); PumpFor(150); }
        PumpFor(600);
        ctrl.StopPrinting();
        PumpUntil([] { return LastStatus(PrinterStateType::Ready); }, 4000);
        CHECK(Printed() == 4);

        std::printf("== M7: IN lai cung du lieu -> in tiep; doi 1 truong -> luot moi ==\n");
        ml = g.logs.size();
        ctrl.StartPrinting(JoinFieldValues({ L"AB  ", L"" }), 10);                       // khác khoảng trắng đệm: vẫn là cùng dữ liệu
        CHECK(PumpUntil([&] { return LogsSince(ml, L"In tiếp: đã in 4/10") == 1; }, 5000));
        PumpUntil([] { return LastStatus(PrinterStateType::Printing); }, 3000);
        ctrl.StopPrinting();
        PumpUntil([] { return LastStatus(PrinterStateType::Ready); }, 4000);
        ml = g.logs.size();
        ctrl.StartPrinting(JoinFieldValues({ L"AB", L"X" }), 10);
        CHECK(PumpUntil([&] { return LogsSince(ml, L"Bắt đầu lượt in mới") == 1; }, 5000));
        CHECK(Val(sim, "RemoteField2") == "X       ");
        PumpUntil([] { return LastStatus(PrinterStateType::Printing); }, 3000);
        ctrl.StopPrinting();
        PumpUntil([] { return LastStatus(PrinterStateType::Ready); }, 4000);

        std::printf("== M5: truong 2 qua dai -> chan ==\n");
        mk = sim.CmdCount(); ml = g.logs.size();
        ctrl.StartPrinting(JoinFieldValues({ L"AB", L"123456789" }), 10);               // 9 > 8
        CHECK(PumpUntil([&] { return LogsSince(ml, L"Trường RemoteField2: dài 9 ký tự") == 1; }, 4000));
        PumpFor(300);
        CHECK(sim.CountSince(mk, 0x9E) == 0 && sim.CountSince(mk, 0x11) == 0);

        std::printf("== M11: du lieu 3 truong, ban tin 2 truong -> chan ==\n");
        mk = sim.CmdCount(); ml = g.logs.size();
        ctrl.StartPrinting(JoinFieldValues({ L"AB", L"X", L"Z" }), 10);
        CHECK(PumpUntil([&] { return LogsSince(ml, L"bản tin chỉ có 2 trường") == 1; }, 4000));
        PumpFor(300);
        CHECK(sim.CountSince(mk, 0x9E) == 0 && sim.CountSince(mk, 0x11) == 0);

        std::printf("== M10: noi dung cu (1 chuoi) -> truong 1, truong 2 khoang trang ==\n");
        ResetValues(sim);
        mk = sim.CmdCount();
        ctrl.StartPrinting(L"HELLO", 10);
        CHECK(PumpUntil([&] { return sim.CountSince(mk, 0x11) == 1; }, 5000));
        CHECK(Pairs(sim) == 2 && Val(sim, "RemoteField1") == "HELLO" && Val(sim, "RemoteField2") == "        ");
        PumpUntil([] { return LastStatus(PrinterStateType::Printing); }, 3000);
        ctrl.StopPrinting();
        PumpUntil([] { return LastStatus(PrinterStateType::Ready); }, 4000);

        std::printf("== M8: nut Upload gui moi truong ==\n");
        ResetValues(sim);
        mk = sim.CmdCount(); ml = g.logs.size();
        ctrl.UploadRemoteFields(JoinFieldValues({ L"QQ", L"WW" }));
        CHECK(PumpUntil([&] { return LogsSince(ml, L"Đã gửi dữ liệu 2 trường: RemoteField1, RemoteField2") == 1; }, 4000));
        CHECK(sim.CountSince(mk, 0x9E) == 1 && Pairs(sim) == 2 && Val(sim, "RemoteField2") == "WW      ");

        std::printf("== M3: ban tin MSG2 (4 truong) ==\n");
        ctrl.SetPrintMessageName("MSG2");
        ctrl.SelectMessage(L"MSG2");
        PumpUntil([] { return !g.states.empty() && g.states.back().remoteFields.size() == 4; }, 3000);
        ResetValues(sim);
        mk = sim.CmdCount();
        ctrl.StartPrinting(JoinFieldValues({ L"A", L"B", L"C", L"" }), 10);
        CHECK(PumpUntil([&] { return sim.CountSince(mk, 0x11) == 1; }, 5000));
        CHECK(sim.CountSince(mk, 0x9E) == 1 && Pairs(sim) == 4 && Val(sim, "RemoteField3") == "C  " && Val(sim, "RemoteField4") == "    ");
        PumpUntil([] { return LastStatus(PrinterStateType::Printing); }, 3000);
        ctrl.StopPrinting();
        PumpUntil([] { return LastStatus(PrinterStateType::Ready); }, 4000);

        std::printf("== M4: ban tin MSG3 (5 truong) -> chan ==\n");
        ctrl.SetPrintMessageName("MSG3");
        ml = g.logs.size();
        ctrl.SelectMessage(L"MSG3");
        CHECK(PumpUntil([&] { return LogsSince(ml, L"chỉ hỗ trợ tối đa 4 trường") >= 1; }, 3000));
        mk = sim.CmdCount(); ml = g.logs.size();
        ctrl.StartPrinting(JoinFieldValues({ L"A", L"B", L"C", L"D" }), 10);
        CHECK(PumpUntil([&] { return LogsSince(ml, L"chỉ hỗ trợ tối đa 4 trường") == 1; }, 4000));
        PumpFor(300);
        CHECK(sim.CountSince(mk, 0x9E) == 0 && sim.CountSince(mk, 0x11) == 0);

        std::printf("== M6: ban tin khong co truong -> van in, khong 158D ==\n");
        ctrl.SetPrintMessageName("MSG0");
        sim.With([](LinxSim& s) { s.hasRemoteFields = false; return 0; });
        mk = sim.CmdCount();
        ctrl.StartPrinting(L"", 10);
        CHECK(PumpUntil([&] { return sim.CountSince(mk, 0x11) == 1; }, 5000));
        CHECK(sim.CountSince(mk, 0x9E) == 0);
        CHECK(PumpUntil([] { return !g.states.empty() && g.states.back().remoteFieldsKnown && g.states.back().remoteFields.empty(); }, 2000));

        ctrl.Disconnect();
        PumpUntil([&] { return !ctrl.IsConnected(); }, 3000);
        ctrl.StopWorkerThread(3000);
    }
    fp.Stop();
    std::printf("\nTong: %d kiem tra, %d FAIL\n", g_run, g_fail);
    return g_fail ? 1 : 0;
}
