// [2026-12-13 R60] Test mực / dung môi / hộp mực theo MP65969-7 + trường hợp thật 12/12
// (màn hình máy: Scheduled Maintenance + không tìm thấy hộp mực + không tìm thấy hộp dung môi; 14H chỉ có bit 6).
//   F1 174D: thiếu hộp mực/dung môi -> UI có cảnh báo, log ON/OFF
//   F2 bấm Bật jet khi mực thấp (bit 3) -> KHÔNG gửi Start Jet, báo lý do
//   F3 bấm IN khi jet tắt + dung môi thấp (bit 4) -> không gửi 0F/11, báo lý do
//   F4 máy ACK Start Jet rồi HUỶ khởi động (tài liệu) -> báo ngay, không treo "Đang khởi động Jet..."
//   F5 máy NAK Start Jet 47 (Ink low) -> báo lý do tiếng Việt
//   F6 máy không hỗ trợ 174D (NAK 17) -> báo 1 lần, thôi hỏi
//   F8-F11 174D mask 1 bit 24-29 / mask 2 bit 0-1 (thiếu/sai/hết hạn hộp, sai loại): đọc TRƯỚC khi khởi động jet, chặn
// Chạy: tests\build_tests.bat (cần cổng 127.0.0.1:29043 trống). Trả 1 nếu có FAIL.
#include "LinxSim.h"
#include <cstdio>
#include <optional>
#include "controller/AppController.h"
#include "controller/PrintPersistData.h"
#include "controller/PrintPersistStorage.h"
#include "rci/RciWarnings.h"

bool PrintPersistStorage::Save(const PrintPersistData&) { return true; }
std::optional<PrintPersistData> PrintPersistStorage::Load() { return std::nullopt; }

static int g_fail = 0, g_run = 0;
#define CHECK(cond) do { ++g_run; if (!(cond)) { ++g_fail; \
    std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

struct LogRec { std::wstring text; int level; };
struct Seen { std::vector<PrinterState> states; std::vector<LogRec> logs; } g;
static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_APP_LOG: { auto* p = (LogMessage*)w; g.logs.push_back({ p->text, p->level }); delete p; return 0; }
    case WM_APP_PRINTER_UPDATE: { auto* p = (PrinterStateMessage*)w; g.states.push_back(p->state); delete p; return 0; }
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
    int n = 0; for (size_t i = mark; i < g.logs.size(); ++i) if (g.logs[i].text.find(sub) != std::wstring::npos) ++n; return n;
}
static bool WarnHas(const std::wstring& sub) {
    if (g.states.empty()) return false;
    for (const auto& w : g.states.back().warnings) if (w.find(sub) != std::wstring::npos) return true;
    return false;
}
static bool LastStatus(PrinterStateType t) { return !g.states.empty() && g.states.back().status == t; }

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    // ---- giải mã (không cần máy) ----
    {
        auto v = DecodeEnhancedErrors((1u << 24) | (1u << 25), 0);
        CHECK(v.size() == 2 && v[0].find(L"hộp mực") != std::wstring::npos && v[1].find(L"hộp dung môi") != std::wstring::npos);
        CHECK(DecodeEnhancedErrors(1u << 31, 0).empty());                              // bit 31 chỉ là cờ
        CHECK(DecodeEnhancedErrors(0, 1u << 20).size() == 1);                          // bit lạ vẫn báo
        CHECK(!CheckJetStartBlockers(0, 3, 0x08).empty() && !CheckJetStartBlockers(0, 3, 0x10).empty());
        CHECK(CheckJetStartBlockers(0, 3, 0x40).empty());                               // chỉ bảo trì định kỳ: vẫn khởi động
        CHECK(DescribeJetStartNak(0x2F).find(L"mực") != std::wstring::npos);
        CHECK(DescribeJetStartNak(0x30).find(L"dung môi") != std::wstring::npos);
        for (int b = 24; b <= 29; ++b) CHECK(!CheckJetStartEnhancedBlockers(1u << b, 0).empty());   // mask 1 bit 24-29 chặn
        CHECK(!CheckJetStartEnhancedBlockers(0, 1u << 0).empty() && !CheckJetStartEnhancedBlockers(0, 1u << 1).empty());
        CHECK(CheckJetStartEnhancedBlockers(1u << 23, 0).empty() && CheckJetStartEnhancedBlockers(1u << 30, 1u << 2).empty());
    }

    WNDCLASSW wc{}; wc.lpfnWndProc = Proc; wc.hInstance = GetModuleHandle(nullptr); wc.lpszClassName = L"LinxFluidTestWnd";
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowExW(0, L"LinxFluidTestWnd", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, nullptr);

    LinxSim sim;
    FakePrinter fp;
    std::atomic<bool> inkLowOnStart{ false };   // máy phát hiện mực thấp đúng lúc khởi động jet
    std::atomic<bool> cartLostOnStart{ false }; // máy phát hiện mất hộp mực đúng lúc khởi động jet
    fp.handler = [&](uint8_t cmd, const Bytes& f) {
        if (cmd == 0x0F && inkLowOnStart) sim.With([](LinxSim& s) { s.errorMask |= 0x08; return 0; });
        if (cmd == 0x0F && cartLostOnStart) sim.With([](LinxSim& s) { s.enh1 |= 1u << 24; return 0; });
        return sim.Handle(cmd, f);
    };
    if (!fp.Start(kRciDefaultPort)) { std::printf("KHONG CHAY DUOC: cong %d dang bi chiem\n", (int)kRciDefaultPort); return 2; }
    // giống máy 12/12: jet tắt, bit 6 Scheduled Maintenance, thiếu cả 2 hộp
    sim.With([](LinxSim& s) { s.jetState = 3; s.printState = 2; s.errorMask = 0x40; s.enh1 = (1u << 24) | (1u << 25); return 0; });

    {
        AppController ctrl(hwnd);
        ctrl.SetLastIp(L"127.0.0.1");
        ctrl.SetAutoReconnectAllowed(true);
        ctrl.SetPrintMessageName("MSG1");
        ctrl.StartWorkerThread();
        size_t ml = g.logs.size();
        ctrl.Connect(L"127.0.0.1");
        CHECK(PumpUntil([&] { return ctrl.IsConnected(); }, 8000));

        // F1
        {
            const bool seen = PumpUntil([] { return WarnHas(L"Không tìm thấy hộp mực") && WarnHas(L"Không tìm thấy hộp dung môi")
                && WarnHas(L"Scheduled Maintenance"); }, 4000);
            std::printf("  F1 thieu hop muc + dung moi (174D): UI canh bao %s; log Warning ON: %d\n", seen ? "CO" : "KHONG",
                LogsSince(ml, L"Warning ON: Không tìm thấy hộp mực"));
            CHECK(seen && LogsSince(ml, L"Warning ON: Không tìm thấy hộp mực") == 1);
            ml = g.logs.size();
            sim.With([](LinxSim& s) { s.enh1 = 0; return 0; });
            const bool off = PumpUntil([] { return !WarnHas(L"hộp mực") && !WarnHas(L"hộp dung môi"); }, 8000);
            std::printf("     lap lai hop -> het canh bao: %s; log Warning OFF: %d\n", off ? "CO" : "KHONG", LogsSince(ml, L"Warning OFF"));
            CHECK(off && LogsSince(ml, L"Warning OFF") >= 1);
        }
        // F2: Bật jet khi mực thấp
        {
            sim.With([](LinxSim& s) { s.errorMask = 0x40 | 0x08; return 0; });
            PumpFor(700);
            const size_t mk = sim.CmdCount(); ml = g.logs.size();
            ctrl.StartJet();
            const bool told = PumpUntil([&] { return LogsSince(ml, L"Không khởi động jet") > 0; }, 3000);
            PumpFor(500);
            std::printf("  F2 bat jet khi muc thap: gui 0F: %d; bao ly do: %s; trang thai treo 'Dang khoi dong': %s\n",
                sim.CountSince(mk, 0x0F), told ? "CO" : "KHONG", LastStatus(PrinterStateType::StartingJet) ? "CO" : "khong");
            CHECK(sim.CountSince(mk, 0x0F) == 0 && told && !LastStatus(PrinterStateType::StartingJet));
        }
        // F3: IN khi jet tắt + dung môi thấp
        {
            sim.With([](LinxSim& s) { s.errorMask = 0x40 | 0x10; return 0; });
            PumpFor(700);
            ctrl.SetCount(5);
            PumpUntil([] { return !g.states.empty(); }, 1000); PumpFor(400);
            const size_t mk = sim.CmdCount(); ml = g.logs.size();
            ctrl.StartPrinting(L"ABC", 5);
            const bool told = PumpUntil([&] { return LogsSince(ml, L"Dung môi thấp") > 0; }, 3000);
            PumpFor(500);
            std::printf("  F3 IN khi jet tat + dung moi thap: gui 0F/11: %d/%d; bao ly do: %s\n",
                sim.CountSince(mk, 0x0F), sim.CountSince(mk, 0x11), told ? "CO" : "KHONG");
            CHECK(sim.CountSince(mk, 0x0F) == 0 && sim.CountSince(mk, 0x11) == 0 && told);
        }
        // F4: máy ACK rồi huỷ khởi động (mực tụt thấp đúng lúc khởi động)
        {
            sim.With([](LinxSim& s) { s.errorMask = 0x40; return 0; });
            PumpFor(700);
            inkLowOnStart = true;
            const size_t mk = sim.CmdCount(); ml = g.logs.size();
            const long long t0 = FakePrinter::NowMs();
            ctrl.StartJet();
            const bool told = PumpUntil([&] { return LogsSince(ml, L"Máy huỷ khởi động jet") > 0; }, 5000);
            const long long dt = FakePrinter::NowMs() - t0;
            PumpFor(400);
            std::printf("  F4 may ACK roi huy khoi dong: gui 0F: %d; bao sau %lld ms: %s; con treo 'Dang khoi dong': %s\n",
                sim.CountSince(mk, 0x0F), dt, told ? "CO" : "KHONG", LastStatus(PrinterStateType::StartingJet) ? "CO" : "khong");
            CHECK(sim.CountSince(mk, 0x0F) == 1 && told && dt < 3000 && !LastStatus(PrinterStateType::StartingJet));
            inkLowOnStart = false;
        }
        // F5: máy NAK 47 Ink low
        {
            sim.With([](LinxSim& s) { s.errorMask = 0x40; s.nakOnLowFluid = true; return 0; });
            PumpFor(700);
            inkLowOnStart = true;
            ml = g.logs.size();
            ctrl.StartJet();
            const bool told = PumpUntil([&] { return LogsSince(ml, L"Máy không khởi động jet: máy báo mực thấp") > 0; }, 4000);
            PumpFor(400);
            std::printf("  F5 may NAK 47 Ink low: bao ly do: %s; con treo 'Dang khoi dong': %s\n", told ? "CO" : "KHONG",
                LastStatus(PrinterStateType::StartingJet) ? "CO" : "khong");
            CHECK(told && !LastStatus(PrinterStateType::StartingJet));
            inkLowOnStart = false;
            sim.With([](LinxSim& s) { s.errorMask = 0x40; s.nakOnLowFluid = false; return 0; });
        }
        // F8: hộp mực không hợp lệ (mask 1 bit 26) -> đọc 174D trước, KHÔNG gửi Start Jet
        {
            sim.With([](LinxSim& s) { s.enh1 = 1u << 26; return 0; });
            PumpFor(300);
            const size_t mk = sim.CmdCount(); ml = g.logs.size();
            ctrl.StartJet();
            const bool told = PumpUntil([&] { return LogsSince(ml, L"Không khởi động jet: Hộp mực không hợp lệ") > 0; }, 3000);
            PumpFor(300);
            const auto c = sim.CmdsSince(mk);
            const bool read174 = std::find(c.begin(), c.end(), (uint8_t)0xAE) != c.end();
            std::printf("  F8 hop muc khong hop le (1,26): doc 174D truoc: %s; gui 0F: %d; bao ly do: %s; UI canh bao: %s\n",
                read174 ? "CO" : "KHONG", sim.CountSince(mk, 0x0F), told ? "CO" : "KHONG", WarnHas(L"Hộp mực không hợp lệ") ? "CO" : "khong");
            CHECK(read174 && sim.CountSince(mk, 0x0F) == 0 && told && WarnHas(L"Hộp mực không hợp lệ"));
        }
        // F9: sai loại dung môi (mask 2 bit 1) qua nút IN (jet tắt) -> không gửi 0F / 11
        {
            sim.With([](LinxSim& s) { s.enh1 = 0; s.enh2 = 1u << 1; return 0; });
            PumpFor(300);
            const size_t mk = sim.CmdCount(); ml = g.logs.size();
            ctrl.StartPrinting(L"ABC", 5);
            const bool told = PumpUntil([&] { return LogsSince(ml, L"Sai loại dung môi") > 0; }, 3000);
            PumpFor(300);
            std::printf("  F9 sai loai dung moi (2,1) khi bam IN: gui 0F/11: %d/%d; bao ly do: %s\n",
                sim.CountSince(mk, 0x0F), sim.CountSince(mk, 0x11), told ? "CO" : "KHONG");
            CHECK(sim.CountSince(mk, 0x0F) == 0 && sim.CountSince(mk, 0x11) == 0 && told);
        }
        // F10: cảnh báo KHÔNG thuộc nhóm chặn (mask 1 bit 23 Jet Start Failure) -> vẫn gửi Start Jet (máy tự quyết)
        {
            sim.With([](LinxSim& s) { s.enh2 = 0; s.enh1 = 1u << 23; return 0; });
            PumpFor(300);
            const size_t mk = sim.CmdCount();
            ctrl.StartJet();
            const bool running = PumpUntil([] { return LastStatus(PrinterStateType::Ready); }, 6000);
            std::printf("  F10 canh bao khong chan (1,23): gui 0F: %d; jet chay: %s\n", sim.CountSince(mk, 0x0F), running ? "CO" : "KHONG");
            CHECK(sim.CountSince(mk, 0x0F) == 1 && running);
            ctrl.StopJet();
            PumpUntil([] { return LastStatus(PrinterStateType::Idle); }, 6000);
            sim.With([](LinxSim& s) { s.enh1 = 0; return 0; });
            PumpFor(300);
        }
        // F11: máy ACK rồi phát hiện mất hộp mực -> phần mềm nhận ra (174D định kỳ), không treo "Đang khởi động"
        {
            cartLostOnStart = true;
            const size_t mk = sim.CmdCount(); ml = g.logs.size();
            const long long t0 = FakePrinter::NowMs();
            ctrl.StartJet();
            const bool told = PumpUntil([&] { return LogsSince(ml, L"Máy huỷ khởi động jet: Không tìm thấy hộp mực") > 0; }, 8000);
            const long long dt = FakePrinter::NowMs() - t0;
            PumpFor(300);
            std::printf("  F11 ACK roi mat hop muc: gui 0F: %d; bao sau %lld ms: %s; con treo: %s\n", sim.CountSince(mk, 0x0F), dt,
                told ? "CO" : "KHONG", LastStatus(PrinterStateType::StartingJet) ? "CO" : "khong");
            CHECK(sim.CountSince(mk, 0x0F) == 1 && told && dt < 3000 && !LastStatus(PrinterStateType::StartingJet));
            cartLostOnStart = false;
            sim.With([](LinxSim& s) { s.enh1 = 0; return 0; });
            PumpFor(300);
        }
        // F7: bình thường (chỉ bảo trì định kỳ) -> vẫn khởi động jet được
        {
            PumpFor(700);
            const size_t mk = sim.CmdCount();
            ctrl.StartJet();
            const bool running = PumpUntil([] { return LastStatus(PrinterStateType::Ready); }, 6000);
            std::printf("  F7 chi bao tri dinh ky (0x40): gui 0F: %d; jet chay: %s\n", sim.CountSince(mk, 0x0F), running ? "CO" : "KHONG");
            CHECK(sim.CountSince(mk, 0x0F) == 1 && running);
        }
        // F6: máy không hỗ trợ 174D
        {
            ctrl.Disconnect(); PumpUntil([&] { return !ctrl.IsConnected(); }, 3000);
            sim.With([](LinxSim& s) { s.supportEnhanced = false; s.enh1 = 1u << 24; return 0; });
            ml = g.logs.size();
            ctrl.Connect(L"127.0.0.1");
            PumpUntil([&] { return ctrl.IsConnected(); }, 8000);
            PumpFor(1500);
            const size_t mk = sim.CmdCount();
            PumpFor(11000);
            std::printf("  F6 may khong ho tro 174D: log 'khong ho tro': %d; gui them 174D sau do: %d; canh bao hop: %s\n",
                LogsSince(ml, L"không hỗ trợ lệnh 174D"), sim.CountSince(mk, 0xAE), WarnHas(L"hộp mực") ? "CO" : "khong");
            CHECK(LogsSince(ml, L"không hỗ trợ lệnh 174D") == 1 && sim.CountSince(mk, 0xAE) == 0 && !WarnHas(L"hộp mực"));
        }
        ctrl.Disconnect();
        PumpUntil([&] { return !ctrl.IsConnected(); }, 3000);
        ctrl.StopWorkerThread(3000);
    }
    fp.Stop();
    std::printf("\nTong: %d kiem tra, %d FAIL\n", g_run, g_fail);
    return g_fail ? 1 : 0;
}
