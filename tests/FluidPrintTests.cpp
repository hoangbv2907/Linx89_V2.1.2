// [2026-12-13] Đang in thì hộp mực / dung môi báo hết hoặc bị tháo - phản hồi của máy (mô phỏng theo MP65969-7) và của phần mềm.
// Hành vi máy theo tài liệu:
//   - "Ink Low"/"Solvent Low" (14H bit 3/4; 8900: Cartridge Empty) phát sinh KHI JET ĐANG CHẠY: jet vẫn chạy 6-8 h (mực) / 12 h (dung môi)
//     bằng bình trong máy, máy vẫn in.
//   - Hết hẳn bình trong máy: Print Failure "07 Ink Tank Empty" / "10 Solvent Tank Empty" -> máy DỪNG IN và TẮT JET.
//   - Tháo hộp (174D mask 1 bit 24/25): chỉ là cảnh báo, máy vẫn in (dùng bình trong máy).
// Kịch bản (sản lượng 20):
//   P1 in 5 bản -> hộp mực báo hết (bit 3)         P2 tháo hộp dung môi (174D bit 25)   P3 tháo hộp mực (174D bit 24)
//   P4 bình mực trong máy cạn: P-STATUS 07, máy dừng in + tắt jet
//   P5 bấm IN khi chưa xử lý                       P6 lắp hộp, xoá lỗi, bấm IN -> in tiếp đủ 20
//   P7 lượt mới, đang in thì bình dung môi cạn (P-STATUS 10)
#include "LinxSim.h"
#include <cstdio>
#include <optional>
#include "controller/AppController.h"
#include "controller/PrintPersistData.h"
#include "controller/PrintPersistStorage.h"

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
static std::string U8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0'); WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), s.data(), n, nullptr, nullptr); return s;
}
static int LogsSince(size_t mark, const std::wstring& sub) {
    int n = 0; for (size_t i = mark; i < g.logs.size(); ++i) if (g.logs[i].find(sub) != std::wstring::npos) ++n; return n;
}
static bool WarnHas(const std::wstring& sub) {
    if (g.states.empty()) return false;
    for (const auto& w : g.states.back().warnings) if (w.find(sub) != std::wstring::npos) return true;
    return false;
}
static bool LastStatus(PrinterStateType t) { return !g.states.empty() && g.states.back().status == t; }
static const char* StName(PrinterStateType t) {
    switch (t) {
    case PrinterStateType::Disconnected: return "Disconnected"; case PrinterStateType::Connected: return "Connected";
    case PrinterStateType::Connecting: return "Connecting"; case PrinterStateType::Reconnecting: return "Reconnecting";
    case PrinterStateType::StartingJet: return "StartingJet"; case PrinterStateType::StopingJet: return "StopingJet";
    case PrinterStateType::Idle: return "Idle"; case PrinterStateType::Ready: return "Ready";
    case PrinterStateType::Printing: return "Printing"; case PrinterStateType::Error: return "Error";
    default: return "Unknown";
    }
}
static const char* CmdName(uint8_t c) {
    switch (c) {
    case 0x0F: return "0F StartJet"; case 0x10: return "10 StopJet"; case 0x11: return "11 StartPrint"; case 0x12: return "12 StopPrint";
    case 0x1E: return "1E LoadMsg"; case 0x8C: return "8C SetCount"; case 0x9D: return "9D ReqField"; case 0x9E: return "9E SendField";
    case 0x61: return "61 MsgList"; case 0x98: return "98 Serial"; case 0xAE: return "AE 174D"; default: return nullptr;
    }
}
// In phản hồi của phần mềm từ mốc: log mới, lệnh điều khiển đã gửi (bỏ poll 14/8D/AE), trạng thái + bộ đếm + cảnh báo trên UI
static void Report(size_t ml, size_t mk, LinxSim& sim) {
    std::printf("     PHAN MEM - log:\n");
    for (size_t i = ml; i < g.logs.size(); ++i) std::printf("        %s\n", U8(g.logs[i]).c_str());
    if (ml == g.logs.size()) std::printf("        (khong co log moi)\n");
    std::string sent;
    for (uint8_t c : sim.CmdsSince(mk)) if (c != 0x14 && c != 0x8D && c != 0xAE) { const char* n = CmdName(c); char b[8];
        if (!n) { std::snprintf(b, sizeof b, "%02X", c); n = b; } sent += sent.empty() ? "" : ", "; sent += n; }
    std::printf("     PHAN MEM - lenh dieu khien gui may: %s\n", sent.empty() ? "(khong, chi hoi trang thai)" : sent.c_str());
    if (!g.states.empty()) {
        const auto& s = g.states.back();
        std::printf("     PHAN MEM - UI: trang thai %s, da in %d/%d\n", StName(s.status), (int)s.printedCount, (int)s.targetCount);
        for (const auto& w : s.warnings) std::printf("        canh bao: %s\n", U8(w).c_str());
    }
}
static void Machine(LinxSim& sim) {
    sim.With([](LinxSim& s) {
        std::printf("     MAY: jet=%02X print=%02X P-STATUS=%02X 14H mask=%08X 174D=%08X/%08X bo dem=%u da in luot nay=%d\n",
            s.jetState, s.printState, s.pStatus, s.errorMask, s.enh1, s.enh2, s.counter, s.prints);
        return 0; });
}
static int Printed() { return g.states.empty() ? -1 : (int)g.states.back().printedCount; }
static void PrintN(LinxSim& sim, int n) {
    for (int i = 0; i < n; ++i) { sim.Trigger(1); PumpFor(150); }
    PumpFor(700);
}

int main() {
    SetConsoleOutputCP(CP_UTF8);
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    {   // [R61] mức / màu / lọc nhật ký
        const std::wstring w = L"⚠️ x", e1 = L"❌ x", e2 = L"⛔ x", e3 = L"🔴 x", n = L"Đã gửi";
        CHECK(LogSeverity(w, 3) == 1 && LogSeverity(w, 2) == 2 && LogSeverity(e1, 4) == 2 && LogSeverity(e2, 0) == 2);
        CHECK(LogSeverity(e3, 1) == 2 && LogSeverity(n, 4 | kLogTech) == 4);
        CHECK(!LogVisible(2 | kLogTech, false) && LogVisible(2 | kLogTech, true) && LogVisible(2, false));
    }
    WNDCLASSW wc{}; wc.lpfnWndProc = Proc; wc.hInstance = GetModuleHandle(nullptr); wc.lpszClassName = L"LinxFluidPrintWnd";
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowExW(0, L"LinxFluidPrintWnd", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, nullptr);

    LinxSim sim;
    FakePrinter fp;
    fp.handler = [&](uint8_t cmd, const Bytes& f) { return sim.Handle(cmd, f); };
    if (!fp.Start(kRciDefaultPort)) { std::printf("KHONG CHAY DUOC: cong %d dang bi chiem\n", (int)kRciDefaultPort); return 2; }
    sim.With([](LinxSim& s) { s.jetState = 0; s.printState = 2; s.errorMask = 0x40; return 0; });   // jet chạy, chỉ có bảo trì định kỳ

    {
        AppController ctrl(hwnd);
        ctrl.SetLastIp(L"127.0.0.1");
        ctrl.SetAutoReconnectAllowed(true);
        ctrl.SetPrintMessageName("MSG1");
        ctrl.StartWorkerThread();
        ctrl.Connect(L"127.0.0.1");
        CHECK(PumpUntil([&] { return ctrl.IsConnected(); }, 8000));
        PumpUntil([] { return LastStatus(PrinterStateType::Ready); }, 4000);

        std::printf("== Bat dau: IN 20 ban, may in 5 ban ==\n");
        ctrl.SetCount(20);
        PumpFor(800);
        size_t ml = g.logs.size(), mk = sim.CmdCount();
        ctrl.StartPrinting(L"ABC", 20);
        CHECK(PumpUntil([] { return LastStatus(PrinterStateType::Printing); }, 5000));
        PrintN(sim, 5);
        Machine(sim); Report(ml, mk, sim);
        CHECK(Printed() == 5);

        std::printf("\n== P1: dang in, hop muc bao het (14H bit 3 Ink Low / 8900 Ink Cartridge Empty) ==\n");
        std::printf("     MAY (tai lieu): jet van chay 6-8 h bang binh trong may -> van in\n");
        ml = g.logs.size(); mk = sim.CmdCount();
        sim.With([](LinxSim& s) { s.errorMask |= 0x08; return 0; });
        PumpFor(800);
        PrintN(sim, 3);
        Machine(sim); Report(ml, mk, sim);
        CHECK(LastStatus(PrinterStateType::Printing) && Printed() == 8);
        CHECK(LogsSince(ml, L"Warning ON") >= 1 && WarnHas(L"Ink"));
        CHECK(sim.CountSince(mk, 0x12) == 0 && sim.CountSince(mk, 0x10) == 0);   // không tự dừng khi máy còn in được

        std::printf("\n== P2: dang in, thao hop dung moi (174D mask 1 bit 25) ==\n");
        std::printf("     MAY (tai lieu): canh bao 3.74, van in bang binh trong may\n");
        ml = g.logs.size(); mk = sim.CmdCount();
        sim.With([](LinxSim& s) { s.enh1 |= 1u << 25; return 0; });
        PumpFor(6000);   // 174D hỏi mỗi 5 s
        PrintN(sim, 2);
        Machine(sim); Report(ml, mk, sim);
        CHECK(LastStatus(PrinterStateType::Printing) && Printed() == 10);
        CHECK(LogsSince(ml, L"Warning ON: Không tìm thấy hộp dung môi") == 1 && WarnHas(L"Không tìm thấy hộp dung môi"));

        std::printf("\n== P3: dang in, thao hop muc (174D mask 1 bit 24) ==\n");
        ml = g.logs.size(); mk = sim.CmdCount();
        const long long t3 = FakePrinter::NowMs();
        sim.With([](LinxSim& s) { s.enh1 |= 1u << 24; return 0; });
        const bool seen3 = PumpUntil([] { return WarnHas(L"Không tìm thấy hộp mực"); }, 7000);
        std::printf("     phan mem thay canh bao sau %lld ms\n", FakePrinter::NowMs() - t3);
        PrintN(sim, 2);
        Machine(sim); Report(ml, mk, sim);
        CHECK(seen3 && LastStatus(PrinterStateType::Printing) && Printed() == 12);

        std::printf("\n== P4: binh muc trong may can -> Print Failure 07 Ink Tank Empty: may DUNG IN + TAT JET ==\n");
        ml = g.logs.size(); mk = sim.CmdCount();
        sim.With([](LinxSim& s) { s.pStatus = 7; s.printState = 2; s.jetState = 2; s.transitionPolls = 4; return 0; });
        PumpFor(3000);
        PrintN(sim, 2);   // photocell vẫn kích nhưng máy không in
        Machine(sim); Report(ml, mk, sim);
        CHECK(!LastStatus(PrinterStateType::Printing) && Printed() == 12);
        CHECK(LogsSince(ml, L"Ink Tank Empty") >= 1);

        std::printf("\n== P5: bam IN lai khi chua lap hop / chua xoa loi ==\n");
        ml = g.logs.size(); mk = sim.CmdCount();
        ctrl.StartPrinting(L"ABC", 20);
        PumpFor(2500);
        Machine(sim); Report(ml, mk, sim);
        CHECK(sim.CountSince(mk, 0x0F) == 0 && sim.CountSince(mk, 0x11) == 0 && Printed() == 12);

        std::printf("\n== P6: lap hop muc + dung moi, xoa loi tren may, bam IN -> in tiep ==\n");
        ml = g.logs.size(); mk = sim.CmdCount();
        sim.With([](LinxSim& s) { s.pStatus = 0; s.errorMask = 0x40; s.enh1 = 0; return 0; });
        PumpFor(6000);
        ctrl.StartPrinting(L"ABC", 20);
        const bool printing6 = PumpUntil([] { return LastStatus(PrinterStateType::Printing); }, 10000);
        PrintN(sim, 8);
        PumpUntil([] { return LastStatus(PrinterStateType::Ready); }, 4000);
        Machine(sim); Report(ml, mk, sim);
        CHECK(printing6 && sim.CountSince(mk, 0x0F) + sim.CountSince(mk, 0x11) >= 1);
        CHECK(Printed() == 20 && sim.With([](LinxSim& s) { return s.prints; }) == 8);

        // [2026-12-14 R61] In bù sau khi đủ sản lượng: KHÔNG bắt SET lại, in tiếp từ số đã in
        std::printf("\n== B1: du 20/20, jet dang chay -> IN BU +5 -> bam IN ==\n");
        ml = g.logs.size(); mk = sim.CmdCount();
        ctrl.AdjustCount(5);
        PumpFor(600);
        ctrl.StartPrinting(L"ABC", 25);
        const bool b1run = PumpUntil([] { return LastStatus(PrinterStateType::Printing); }, 5000);
        PrintN(sim, 5);
        PumpUntil([] { return LastStatus(PrinterStateType::Ready); }, 4000);
        Machine(sim); Report(ml, mk, sim);
        CHECK(b1run && LogsSince(ml, L"SET lại") == 0 && LogsSince(ml, L"In tiếp: đã in 20/25") == 1);
        CHECK(sim.CountSince(mk, 0x8C) == 0 && Printed() == 25 && sim.CountSince(mk, 0x12) >= 1);

        std::printf("\n== B2: tat jet (Idle) -> IN BU +3 -> bam IN: tu bat jet, in tiep ==\n");
        ctrl.StopJet();
        CHECK(PumpUntil([] { return LastStatus(PrinterStateType::Idle); }, 8000));
        ml = g.logs.size(); mk = sim.CmdCount();
        ctrl.AdjustCount(3);
        PumpFor(600);
        const bool b2hint = LogsSince(ml, L"bấm IN để in tiếp 3 bản") == 1;
        ctrl.StartPrinting(L"ABC", 28);
        const bool b2run = PumpUntil([] { return LastStatus(PrinterStateType::Printing); }, 10000);
        PrintN(sim, 3);
        PumpUntil([] { return LastStatus(PrinterStateType::Ready); }, 4000);
        Machine(sim); Report(ml, mk, sim);
        CHECK(b2hint && b2run && sim.CountSince(mk, 0x0F) == 1 && LogsSince(ml, L"In tiếp: đã in 25/28") == 1);
        CHECK(LogsSince(ml, L"SET lại") == 0 && sim.CountSince(mk, 0x8C) == 0 && Printed() == 28);

        std::printf("\n== P7: luot moi 6 ban, in 2 ban thi binh dung moi can -> Print Failure 10 Solvent Tank Empty ==\n");
        ctrl.SetCount(6);
        PumpFor(800);
        ml = g.logs.size(); mk = sim.CmdCount();
        ctrl.StartPrinting(L"ABC", 6);
        PumpUntil([] { return LastStatus(PrinterStateType::Printing); }, 5000);
        PrintN(sim, 2);
        sim.With([](LinxSim& s) { s.errorMask |= 0x10; s.pStatus = 10; s.printState = 2; s.jetState = 2; s.transitionPolls = 4; return 0; });
        PumpFor(3000);
        Machine(sim); Report(ml, mk, sim);
        CHECK(!LastStatus(PrinterStateType::Printing) && Printed() == 2 && LogsSince(ml, L"Solvent Tank Empty") >= 1);

        ctrl.Disconnect();
        PumpUntil([&] { return !ctrl.IsConnected(); }, 3000);
        ctrl.StopWorkerThread(3000);
    }
    fp.Stop();
    std::printf("\nTong: %d kiem tra, %d FAIL\n", g_run, g_fail);
    return g_fail ? 1 : 0;
}
