// [2026-12-06] Test TÁI HIỆN rủi ro (đánh giá luồng hệ thống): KHÔNG phải test hồi quy.
// Mỗi kịch bản đo hành vi THỰC TẾ của AppController + RciClient trên máy in giả (LinxSim) có chèn lỗi
// (trả lời trễ, không trả lời, NAK, reset bộ đếm...), rồi so với hành vi MONG ĐỢI:
//   "TAI HIEN"       = rủi ro có thật trên phần mềm hiện tại
//   "KHONG TAI HIEN" = phần mềm đã xử lý đúng
// [R56/R57] Trả mã 1 nếu một mục ĐÃ SỬA (R56: P1/P2, R57: N1 N2 N4 N5 N6) tái hiện trở lại; các mục P3 (D7, T1L, T2, T3) chỉ để theo dõi.
// Chạy: tests\build_risk_tests.bat (cần cổng TEST_PORT/29043 còn trống).
#include "LinxSim.h"
#include <cstdarg>
#include <cstdio>
#include <optional>
#include <string>
#include <vector>
#include "controller/AppController.h"
#include "controller/PrintPersistData.h"
#include "controller/PrintPersistStorage.h"
#include "debug/RciTrace.h"

// ---------------- lưu tiến độ: ghi lại mọi lần Save (không đụng file thật) ----------------
struct SaveRec { long long t; uint32_t target, printed; };
static std::mutex g_saveMu;
static std::vector<SaveRec> g_saves;
static PrintPersistData g_lastSaved;                    // [R57] bản lưu cuối (giả lập file last_print_data.json)
static std::optional<PrintPersistData> g_loadData;      // dữ liệu trả cho Load() (mở lại phần mềm)
bool PrintPersistStorage::Save(const PrintPersistData& d) {
    std::lock_guard<std::mutex> l(g_saveMu);
    g_saves.push_back({ FakePrinter::NowMs(), d.targetCount, d.printedCount });
    g_lastSaved = d;
    return true;
}
std::optional<PrintPersistData> PrintPersistStorage::Load() { return g_loadData; }
static int SavesBetween(long long a, long long b, bool needPrinted) {
    std::lock_guard<std::mutex> l(g_saveMu);
    int n = 0;
    for (auto& s : g_saves) if (s.t >= a && s.t <= b && (!needPrinted || s.printed > 0)) ++n;
    return n;
}

// ---------------- "UI": ghi lại WM_APP_* ----------------
struct LogRec { std::wstring text; int level; };
struct Seen { std::vector<PrinterState> states; std::vector<bool> conn; std::vector<LogRec> logs; } g;
static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_APP_LOG: { auto* p = (LogMessage*)w; g.logs.push_back({ p->text, p->level }); delete p; return 0; }
    case WM_APP_PRINTER_UPDATE: {
        auto* p = (PrinterStateMessage*)w;
        PrinterState s = p->state; s.targetCount = p->targetCount; s.printedCount = p->printedCount;
        g.states.push_back(s); delete p; return 0;
    }
    case WM_APP_CONNECTION_UPDATE: { auto* p = (ConnectionMessage*)w; g.conn.push_back(p->connected); delete p; return 0; }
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
static long long Now() { return FakePrinter::NowMs(); }
static bool LastStatus(PrinterStateType t) { return !g.states.empty() && g.states.back().status == t; }
static bool SawConnSince(size_t mark, bool v) { for (size_t i = mark; i < g.conn.size(); ++i) if (g.conn[i] == v) return true; return false; }
static int CountLogSince(size_t mark, const std::wstring& sub) {
    int n = 0; for (size_t i = mark; i < g.logs.size(); ++i) if (g.logs[i].text.find(sub) != std::wstring::npos) ++n; return n;
}
static int CountLevelSince(size_t mark, int level) { int n = 0; for (size_t i = mark; i < g.logs.size(); ++i) if ((g.logs[i].level & 0x0F) == level) ++n; return n; }   // [R61] bỏ cờ kLogTech
static int Printed() { return g.states.empty() ? -1 : (int)g.states.back().printedCount; }

// ---------------- chèn lỗi vào máy in giả ----------------
struct Inject {
    std::mutex m;
    std::map<uint8_t, int> delayOnce, silent, sent;
    std::map<uint8_t, uint8_t> nakOnce;
    int zeroCount8D = 0;   // [tái đánh giá] N lần trả lời 8DH kế tiếp báo bộ đếm = 0 (giá trị đọc bất thường)
    std::vector<std::pair<long long, uint8_t>> times;
    int Sent(uint8_t c) { std::lock_guard<std::mutex> l(m); return sent[c]; }
    long long FirstAfter(uint8_t c, long long t) {
        std::lock_guard<std::mutex> l(m);
        for (auto& p : times) if (p.second == c && p.first >= t) return p.first;
        return -1;
    }
    void Reset() { std::lock_guard<std::mutex> l(m); delayOnce.clear(); silent.clear(); nakOnce.clear(); zeroCount8D = 0; }
} inj;

static AppController* C = nullptr;
static LinxSim* S = nullptr;
static FakePrinter* FP = nullptr;

static int SimPrints() { return S->With([](LinxSim& s) { return s.prints; }); }
static bool SimPrinting() { return S->With([](LinxSim& s) { return s.printState == 4; }); }

static bool EnsureConnected() {
    if (C->IsConnected()) return true;
    C->SetAutoReconnectAllowed(true);
    C->Connect(L"127.0.0.1");
    return PumpUntil([] { return C->IsConnected(); }, 8000) && PumpUntil([] { return !g.states.empty() &&
        (LastStatus(PrinterStateType::Ready) || LastStatus(PrinterStateType::Idle) || LastStatus(PrinterStateType::Printing)); }, 4000);
}
// Máy sẵn sàng (jet chạy, không in), SET số lượng mục tiêu.
static bool Prepare(int target) {
    inj.Reset();
    EnsureConnected();
    S->With([](LinxSim& s) { s.jetState = 0; s.printState = 2; s.pStatus = 0; s.errorMask = 0; s.knownMessage = "MSG1"; return 0; });
    if (!PumpUntil([] { return LastStatus(PrinterStateType::Ready); }, 4000)) return false;
    const int n0 = inj.Sent(0x8C);
    C->SetCount(target);
    const bool ok = PumpUntil([&] { return inj.Sent(0x8C) > n0 && !g.states.empty() && (int)g.states.back().targetCount == target
        && g.states.back().printedCount == 0; }, 4000);
    PumpFor(200);
    return ok;
}
static bool StartJob(int target) {
    const int n0 = inj.Sent(0x11);
    C->StartPrinting(L"ABC", target);
    return PumpUntil([&] { return inj.Sent(0x11) > n0 && SimPrinting() && LastStatus(PrinterStateType::Printing); }, 6000);
}
// Dây chuyền chạy `rate` bản/giây tới khi máy dừng in (hoặc đủ maxPrints / hết maxMs). Trả tổng số bản in thật.
static int RunLine(int rate, int maxPrints, int maxMs) {
    const long long end = Now() + maxMs;
    const int step = 1000 / rate;
    while (Now() < end) {
        if (!SimPrinting() || SimPrints() >= maxPrints) break;
        S->Trigger(1);
        PumpFor(step);
    }
    PumpFor(800);
    return SimPrints();
}
static void StopAndSettle() {
    inj.Reset();
    if (C->IsConnected() && SimPrinting()) { C->StopPrinting(); PumpUntil([] { return !SimPrinting(); }, 4000); }
    S->With([](LinxSim& s) { s.printState = 2; s.knownMessage = "MSG1"; return 0; });
    PumpUntil([] { return LastStatus(PrinterStateType::Ready) || LastStatus(PrinterStateType::Idle); }, 3000);
}

// ---------------- kết quả ----------------
struct Res { std::string id, what; bool reproduced; std::string detail; };
static std::vector<Res> g_res;
static void Report(const char* id, const char* what, bool reproduced, const std::string& detail) {
    g_res.push_back({ id, what, reproduced, detail });
    std::printf("  %-6s %-15s %s\n", id, reproduced ? "TAI HIEN" : "KHONG TAI HIEN", detail.c_str());
}
static std::string F(const char* fmt, ...) {
    char b[512]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof(b), fmt, a); va_end(a); return b;
}

int main() {
    WNDCLASSW wc{}; wc.lpfnWndProc = Proc; wc.hInstance = GetModuleHandle(nullptr); wc.lpszClassName = L"LinxRiskTestWnd";
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowExW(0, L"LinxRiskTestWnd", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, nullptr);

    LinxSim sim; S = &sim;
    FakePrinter fp; FP = &fp;
    fp.handler = [&](uint8_t cmd, const Bytes& f) -> Reply {
        int d = 0;
        bool zero = false;
        {
            std::lock_guard<std::mutex> l(inj.m);
            inj.sent[cmd]++;
            inj.times.push_back({ Now(), cmd });
            if (inj.silent[cmd] > 0) { inj.silent[cmd]--; Reply r; r.none = true; return r; }
            auto it = inj.nakOnce.find(cmd);
            if (it != inj.nakOnce.end()) { Reply r; r.wire = MakeReply(false, 0, it->second, cmd); inj.nakOnce.erase(it); return r; }
            d = inj.delayOnce[cmd]; inj.delayOnce[cmd] = 0;
            if (cmd == 0x8D && inj.zeroCount8D > 0) { inj.zeroCount8D--; zero = true; }
        }
        if (zero) {
            std::string nm = sim.With([](LinxSim& s) { return s.countReplyHasName ? s.knownMessage : std::string(); });
            Bytes dd{ 0, 0, 0, 0 };
            if (!nm.empty()) { nm.resize(16, '\0'); dd.insert(dd.end(), nm.begin(), nm.end()); }   // [R59] máy thật: chỉ 4 byte
            Reply r; r.wire = MakeReply(true, 0, 0, cmd, dd); r.delayMs = d;
            return r;
        }
        Reply r = sim.Handle(cmd, f);
        r.delayMs = d;
        return r;
    };
    if (!fp.Start(kRciDefaultPort)) { std::printf("KHONG CHAY DUOC: cong %d dang bi chiem\n", (int)kRciDefaultPort); return 2; }
    PrintPersistData n4bSnap;   // [R57]

    {
        AppController ctrl(hwnd); C = &ctrl;
        ctrl.SetLastIp(L"127.0.0.1");
        ctrl.SetAutoReconnectAllowed(true);
        ctrl.SetPrintMessageName("MSG1");
        ctrl.StartWorkerThread();
        if (!EnsureConnected()) { std::printf("khong ket noi duoc may in gia\n"); return 2; }

        // ===== R0: đối chứng - in 30 bản, 10 bản/s, không có lỗi =====
        std::printf("[R0] Doi chung (khong chen loi)\n");
        long long r0a = 0, r0b = 0; int r0over = 0;
        {
            Prepare(30); StartJob(30);
            r0a = Now();
            const int p = RunLine(10, 80, 9000);
            r0b = Now();
            r0over = p - 30;
            Report("R0", "doi chung", r0over > 2, F("in that %d / muc tieu 30 -> thua %d; hien thi %d", p, r0over, Printed()));
            StopAndSettle();
        }

        // ===== D1: trả lời trễ hơn thời gian chờ -> lệch cặp gửi/nhận =====
        std::printf("[D1] Tra loi tre (8DH tre 700 ms > 500 ms) khi dang in 10 ban/s, muc tieu 30\n");
        {
            Prepare(30); StartJob(30);
            for (int i = 0; i < 5; ++i) { S->Trigger(1); PumpFor(100); }
            const size_t ml = g.logs.size(), mc = g.conn.size();
            inj.delayOnce[0x8D] = 700;
            const int p = RunLine(10, 120, 12000);
            const int over = p - 30;
            const bool disc = SawConnSince(mc, false);
            const int mism = CountLogSince(ml, L"sai Command ID");
            Report("D1", "lech cap TX/RX", over > r0over + 2 || disc,
                F("in that %d -> thua %d (doi chung %d); mat ket noi: %s; log 'sai Command ID': %d", p, over, r0over, disc ? "CO" : "khong", mism));
            StopAndSettle();
        }
        {
            std::printf("[D1c] Nhu D1 nhung tre xay ra khi GAN DU (da in 26/30)\n");
            Prepare(30); StartJob(30);
            for (int i = 0; i < 26; ++i) { S->Trigger(1); PumpFor(100); }
            const size_t mc = g.conn.size();
            inj.delayOnce[0x8D] = 700;
            const long long t0 = Now();
            const int p = RunLine(10, 120, 12000);
            const bool disc = SawConnSince(mc, false);
            // [R56] tieu chi: mat ket noi gia, hoac thua NHIEU HON phan do may tra loi cham gay ra (0,7 s x 10 ban/s = 7)
            Report("D1c", "lech cap, gan du", p - 30 > r0over + 7 || disc,
                F("in that %d -> thua %d (doi chung %d); mat ket noi gia: %s; thoi gian %lld ms", p, p - 30, r0over, disc ? "CO" : "khong", Now() - t0));
            StopAndSettle();
        }
        {
            std::printf("[D1b] 14H tre 700 ms khi dung yen: tre 1 nhip keo dai?\n");
            Prepare(5);
            inj.delayOnce[0x14] = 700;
            PumpFor(1500);
            // đo độ trễ nhận biết cảnh báo: bật Ink Low, xem bao lâu UI thấy
            const long long t0 = Now();
            S->With([](LinxSim& s) { s.errorMask = 0x08; return 0; });
            PumpUntil([] { return !g.states.empty() && !g.states.back().warnings.empty(); }, 4000);
            const long long lag = Now() - t0;
            S->With([](LinxSim& s) { s.errorMask = 0; return 0; });
            PumpUntil([] { return !g.states.empty() && g.states.back().warnings.empty(); }, 4000);
            Report("D1b", "tre 1 nhip 14H", lag > 450, F("UI thay canh bao sau %lld ms (binh thuong <= ~300 ms)", lag));
            // để socket hết lệch trước kịch bản sau
            C->Disconnect(); PumpUntil([] { return !C->IsConnected(); }, 3000); EnsureConnected();
        }

        // ===== D2: đọc mốc đếm thất bại lúc bắt đầu in =====
        std::printf("[D2] 8DH bi NAK dung luc doc moc dem (truoc Start Print), muc tieu 10, 5 ban/s\n");
        {
            Prepare(10);    // 140D: bộ đếm máy = 10
            const size_t ml = g.logs.size();
            inj.nakOnce[0x8D] = 0x51;
            StartJob(10);
            const int p = RunLine(5, 40, 8000);
            const bool done = CountLogSince(ml, L"đạt số lượng") > 0;
            Report("D2", "moc dem = 0", p < 10, F("in that %d / 10; phan mem bao 'da dat': %s; hien thi %d", p, done ? "CO" : "khong", Printed()));
            StopAndSettle();
        }

        // ===== D3: bộ đếm trên máy bị reset / đổi bản tin trên bảng điều khiển =====
        std::printf("[D3a] Reset bo dem tren may khi da in 3/10 (10 ban/s, toi da 60 ban)\n");
        {
            Prepare(10); StartJob(10);
            for (int i = 0; i < 3; ++i) { S->Trigger(1); PumpFor(150); }
            PumpFor(500);
            const size_t ml = g.logs.size();
            S->With([](LinxSim& s) { s.counter = 0; return 0; });
            const int p = RunLine(10, 60, 7000);
            const bool stillPrinting = SimPrinting();
            Report("D3a", "reset bo dem", p > 12, F("in that %d / 10; may van in: %s; canh bao: %d dong; hien thi %d",
                p, stillPrinting ? "CO" : "khong", CountLevelSince(ml, 1) + CountLevelSince(ml, 2), Printed()));
            StopAndSettle();
        }
        std::printf("[D3b] Doi ban tin tren bang dieu khien may (MSG1 -> MSG2, bo dem MSG2 = 1000) khi da in 3/10\n");
        {
            Prepare(10); StartJob(10);
            for (int i = 0; i < 3; ++i) { S->Trigger(1); PumpFor(150); }
            PumpFor(500);
            const size_t ml = g.logs.size();
            S->With([](LinxSim& s) { s.knownMessage = "MSG2"; s.counter = 1000; return 0; });
            const int p = RunLine(10, 60, 4000);
            const bool done = CountLogSince(ml, L"đạt số lượng") > 0;
            // [R59] may that khong tra ten ban tin (141D 4 byte) -> nhan biet qua bo dem thay doi bat thuong
            const bool warned = CountLogSince(ml, L"MSG2") > 0 || CountLogSince(ml, L"thay đổi bất thường") > 0;
            Report("D3b", "doi ban tin", done || !warned || p > 10, F("in that %d / 10; bao 'da dat': %s; canh bao doi ban tin: %s; hien thi %d",
                p, done ? "CO" : "khong", warned ? "CO" : "khong", Printed()));
            StopAndSettle();
        }
        std::printf("[D3c] Nhu D3b nhung may CO tra ten ban tin trong 141D (kieu tai lieu)\n");
        {
            S->With([](LinxSim& s) { s.countReplyHasName = true; return 0; });
            Prepare(10); StartJob(10);
            for (int i = 0; i < 3; ++i) { S->Trigger(1); PumpFor(150); }
            PumpFor(500);
            const size_t ml = g.logs.size();
            S->With([](LinxSim& s) { s.knownMessage = "MSG2"; s.counter = 1000; return 0; });
            const int p = RunLine(10, 60, 4000);
            const bool done = CountLogSince(ml, L"đạt số lượng") > 0;
            const bool warned = CountLogSince(ml, L"MSG2") > 0;
            Report("D3c", "doi ban tin (co ten)", done || !warned || p > 10, F("in that %d / 10; bao 'da dat': %s; canh bao ten MSG2: %s; hien thi %d",
                p, done ? "CO" : "khong", warned ? "CO" : "khong", Printed()));
            StopAndSettle();
            S->With([](LinxSim& s) { s.countReplyHasName = false; return 0; });
        }

        // ===== D4: số in thừa bị che / bản in cuối không được tính =====
        std::printf("[D4a] In nhanh (13 ban giua 2 lan hoi), muc tieu 10\n");
        {
            Prepare(10); StartJob(10);
            PumpFor(400);
            const size_t ml = g.logs.size();
            S->Trigger(13);
            PumpUntil([] { return !SimPrinting(); }, 3000);
            PumpFor(1000);
            const int shown = Printed(), real = SimPrints();
            const bool told = CountLogSince(ml, L"thừa") > 0 || CountLogSince(ml, std::to_wstring(real)) > 0;
            Report("D4a", "che so in thua", shown != real && !told, F("in that %d, hien thi %d, nhat ky co so that: %s", real, shown, told ? "CO" : "khong"));
            StopAndSettle();
        }
        std::printf("[D4b] Nguoi van hanh dung in tren may ngay sau 2 ban (chua kip hoi), muc tieu 20\n");
        {
            Prepare(20); StartJob(20);
            for (int i = 0; i < 3; ++i) S->Trigger(1);
            PumpUntil([] { return Printed() == 3; }, 3000);
            S->With([](LinxSim& s) { s.counter += 2; s.prints += 2; s.printState = 2; return 0; });
            PumpFor(1500);
            Report("D4b", "ban in cuoi", Printed() != SimPrints(), F("in that %d, hien thi %d", SimPrints(), Printed()));
            StopAndSettle();
        }

        // ===== D5: lưu tiến độ trong lúc in =====
        std::printf("[D5] Luu tien do trong luc in (du lieu tu R0: 30 ban trong ~%lld ms)\n", r0b - r0a);
        {
            const int n = SavesBetween(r0a, r0b, true);
            Report("D5", "luu tien do", n == 0, F("so lan luu co so da in > 0 trong luc in: %d (mat dien giua ca -> mat tien do)", n));
        }

        // ===== D6: lệnh dừng in =====
        std::printf("[D6b] May khong tra loi lenh Dung in lan dau (encoder dung giua ban in), 5 ban/s\n");
        {
            Prepare(50); StartJob(50);
            for (int i = 0; i < 3; ++i) { S->Trigger(1); PumpFor(150); }
            const size_t ml = g.logs.size();
            const int n0 = inj.Sent(0x12);
            inj.silent[0x12] = 1;
            const long long t0 = Now();
            C->StopPrinting();
            const int p0 = SimPrints();
            RunLine(5, 200, 5000);
            const int sent = inj.Sent(0x12) - n0;
            const bool still = SimPrinting();
            Report("D6b", "dung in khong ACK", still, F("lenh 12H gui %d lan; sau 5 s may van in: %s (in them %d ban); bao loi: %s; UI dang: %s",
                sent, still ? "CO" : "khong", SimPrints() - p0, CountLevelSince(ml, 2) > 0 ? "CO" : "khong",
                LastStatus(PrinterStateType::Printing) ? "Printing" : "khac"));
            (void)t0;
            StopAndSettle();
        }
        std::printf("[D6c] Du san luong nhung may khong tra loi lenh Dung lan dau, muc tieu 10, 10 ban/s\n");
        {
            Prepare(10); StartJob(10);
            inj.silent[0x12] = 1;
            const int p = RunLine(10, 80, 10000);
            // [R56] tieu chi: thua NHIEU HON thoi gian cho lan dung dau (0,7 s x 10 ban/s = 7) + 2
            Report("D6c", "dung khi du, 12H mat", p - 10 > r0over + 9, F("in that %d -> thua %d (doi chung %d)", p, p - 10, r0over));
            StopAndSettle();
        }

        // ===== D7: gửi nội dung (158D) không có trả lời =====
        std::printf("[D7] Upload noi dung: may khong tra loi 158D\n");
        {
            Prepare(5);
            const size_t ml = g.logs.size();
            inj.silent[0x9E] = 1;
            C->UploadRemoteFieldData(L"RemoteField1", L"AB");
            PumpFor(4500);
            std::string lines;
            for (size_t i = ml; i < g.logs.size(); ++i) lines += F("[%d]", g.logs[i].level);
            const bool err = CountLevelSince(ml, 2) > 0;
            Report("D7", "upload khong bao", !err, F("bao loi (muc 2): %s; cac dong nhat ky (muc): %s", err ? "CO" : "khong", lines.c_str()));
            C->Disconnect(); PumpUntil([] { return !C->IsConnected(); }, 3000); EnsureConnected();
        }

        // ===== T1/T2: độ trễ của lệnh DỪNG khi worker đang bận =====
        std::printf("[T1] Bam DUNG 200 ms sau khi bam IN, may tra loi 157D cham 2,5 s\n");
        {
            Prepare(10);
            inj.delayOnce[0x9D] = 2500;
            const int n11 = inj.Sent(0x11), n12 = inj.Sent(0x12);
            C->StartPrinting(L"ABC", 10);
            PumpFor(200);
            const long long tStop = Now();
            C->StopPrinting();
            PumpUntil([&] { return inj.Sent(0x12) > n12; }, 10000);
            const long long t12 = inj.FirstAfter(0x12, tStop);
            const bool startAfterStop = inj.Sent(0x11) > n11;
            // [R56] tach: T1 = Start Print van bi gui sau khi bam DUNG (loi); T1L = do tre (gioi han con lai: phai cho lenh dang chay xong)
            Report("T1", "IN sau khi bam DUNG", startAfterStop,
                F("Start Print van duoc gui sau khi bam DUNG: %s", startAfterStop ? "CO" : "khong"));
            Report("T1L", "tre lenh DUNG", (t12 - tStop) > 1000, F("lenh dung toi may sau %lld ms (cho tra loi 157D cham 2,5 s)", t12 - tStop));
            StopAndSettle();
        }
        std::printf("[T2] Bam DUNG IN khi dang cho may tra loi Start Jet (tre 4 s)\n");
        {
            inj.Reset();
            S->With([](LinxSim& s) { s.jetState = 3; s.printState = 2; return 0; });
            PumpUntil([] { return LastStatus(PrinterStateType::Idle); }, 3000);
            inj.delayOnce[0x0F] = 4000;
            const int n12 = inj.Sent(0x12);
            C->StartJet();
            PumpFor(150);
            const long long tStop = Now();
            C->StopPrinting();
            PumpUntil([&] { return inj.Sent(0x12) > n12; }, 12000);
            const long long t12 = inj.FirstAfter(0x12, tStop);
            Report("T2", "DUNG khi Start Jet", (t12 - tStop) > 1000, F("lenh dung toi may sau %lld ms", t12 - tStop));
            PumpUntil([] { return LastStatus(PrinterStateType::Ready); }, 8000);
        }
        std::printf("[T3] May treo (TCP con song, khong tra loi gi)\n");
        {
            Prepare(5);
            const size_t mc = g.conn.size();
            { std::lock_guard<std::mutex> l(inj.m); inj.silent[0x14] = 1000; inj.silent[0x8D] = 1000; }
            const long long t0 = Now();
            PumpUntil([&] { return SawConnSince(mc, false); }, 15000);
            const long long dt = Now() - t0;
            inj.Reset();
            Report("T3", "phat hien may treo", dt > 3000, F("phan mem bao mat ket noi sau %lld ms", dt));
            EnsureConnected();
        }
        std::printf("[T4] Chi phi ghi Debug (RciTrace bat) cho moi giao dich\n");
        {
            RciTrace::Instance().SetEnabled(true);
            const Bytes tx = RciClient::BuildFrame(0x11), rx = MakeReply(true, 0, 0, 0x11);
            const int N = 500;
            long long worst = 0;
            const auto a = std::chrono::steady_clock::now();
            for (int i = 0; i < N; ++i) {
                const auto t = std::chrono::steady_clock::now();
                RciTrace::Instance().Record(tx, rx, true, 1);
                worst = (std::max)(worst, (long long)std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t).count());
            }
            const double avg = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - a).count() / N;
            RciTrace::Instance().SetEnabled(false);
            Report("T4", "chi phi Debug", avg > 2000, F("trung binh %.0f us / giao dich, lau nhat %lld us", avg, worst));
        }

        // ===== D6a: bấm DỪNG khi đã mất kết nối =====
        std::printf("[D6a] Bam DUNG IN khi chua ket noi\n");
        {
            C->Disconnect(); PumpUntil([] { return !C->IsConnected(); }, 3000); PumpFor(300);
            const size_t ml = g.logs.size();
            const int n12 = inj.Sent(0x12);
            C->StopPrinting();
            PumpFor(800);
            const bool claim = CountLogSince(ml, L"Đã gửi lệnh dừng in") > 0;
            Report("D6a", "bao sai da dung", claim && inj.Sent(0x12) == n12,
                F("lenh 12H gui: %d; nhat ky ghi 'Da gui lenh dung in': %s", inj.Sent(0x12) - n12, claim ? "CO" : "khong"));
        }

        // ===================== TÁI ĐÁNH GIÁ SAU R56: rủi ro mới / còn lại (N*) =====================
        std::printf("[N1] May dung vi LOI khi da in 5/20; xoa loi va bam IN tren bang dieu khien may (10 ban/s)\n");
        {
            Prepare(20); StartJob(20);
            for (int i = 0; i < 5; ++i) { S->Trigger(1); PumpFor(150); }
            PumpFor(400);
            const size_t ml = g.logs.size();
            S->With([](LinxSim& s) { s.pStatus = 20; s.printState = 2; return 0; });
            PumpFor(1200);
            S->With([](LinxSim& s) { s.pStatus = 0; s.printState = 4; return 0; });
            PumpUntil([] { return LastStatus(PrinterStateType::Printing); }, 3000);
            const int p = RunLine(10, 80, 6000);
            const bool still = SimPrinting();
            Report("N1", "in tiep sau loi", p > 22, F("in that %d / 20; may van in: %s; canh bao 'khong tu dung': %s; hien thi %d",
                p, still ? "CO" : "khong", CountLogSince(ml, L"KHÔNG tự dừng") > 0 ? "CO" : "khong", Printed()));
            StopAndSettle();
        }
        std::printf("[N2] May tra loi Start Print tre 3,5 s (> 3 s) nhung VAN in, muc tieu 10, 10 ban/s\n");
        {
            Prepare(10);
            const size_t ml = g.logs.size();
            inj.delayOnce[0x11] = 3500;
            C->StartPrinting(L"ABC", 10);
            PumpUntil([] { return SimPrinting(); }, 8000);
            PumpFor(3800);   // chờ phần mềm hết thời gian chờ Start Print
            const int p = RunLine(10, 60, 6000);
            Report("N2", "Start Print tre", p > 12, F("in that %d / 10; phan mem bao 'Loi StartPrint': %s; may van in: %s; hien thi %d",
                p, CountLogSince(ml, L"Lỗi StartPrint") > 0 ? "CO" : "khong", SimPrinting() ? "CO" : "khong", Printed()));
            StopAndSettle();
        }
        std::printf("[N3] Du san luong, may KHONG BAO GIO tra loi lenh Dung (5 ban/s, theo doi 12 s)\n");
        {
            Prepare(10); StartJob(10);
            const size_t ml = g.logs.size();
            const int n12 = inj.Sent(0x12);
            { std::lock_guard<std::mutex> l(inj.m); inj.silent[0x12] = 1000; }
            const long long t0 = Now();
            RunLine(5, 200, 12000);
            const long long t1 = Now();
            long long gap = 0, prev = -1;
            {
                std::lock_guard<std::mutex> l(inj.m);
                for (auto& x : inj.times) if (x.second == 0x14 && x.first >= t0 && x.first <= t1) {
                    if (prev >= 0) gap = (std::max)(gap, x.first - prev);
                    prev = x.first;
                }
            }
            const int errs = CountLogSince(ml, L"HÃY DỪNG");
            Report("N3", "dung khong ACK mai", errs > 2 || gap > 3000,
                F("12H gui %d lan / 12 s; dong 'HAY DUNG IN TREN MAY': %d; khoang lon nhat giua 2 lan hoi status %lld ms",
                    inj.Sent(0x12) - n12, errs, gap));
            inj.Reset();
            StopAndSettle();
        }
        std::printf("[N4] Ngat ket noi roi ket noi lai khi dang in 3/10 (giong mo lai phan mem giua ca)\n");
        {
            Prepare(10); StartJob(10);
            for (int i = 0; i < 3; ++i) { S->Trigger(1); PumpFor(150); }
            PumpFor(400);
            C->Disconnect(); PumpUntil([] { return !C->IsConnected(); }, 3000);
            EnsureConnected();
            const size_t ml = g.logs.size();
            const int p = RunLine(10, 60, 5000);
            Report("N4", "noi lai giua ca", p > 12, F("in that %d / 10; may van in: %s; canh bao 'khong tu dung': %s",
                p, SimPrinting() ? "CO" : "khong", CountLogSince(ml, L"KHÔNG tự dừng") > 0 ? "CO" : "khong"));
            StopAndSettle();
        }
        std::printf("[N5] 1 lan doc bo dem bat thuong (8DH bao 0) khi da in 5/50, 10 ban/s\n");
        {
            Prepare(50); StartJob(50);
            for (int i = 0; i < 5; ++i) { S->Trigger(1); PumpFor(150); }
            PumpFor(400);
            const size_t ml = g.logs.size();
            { std::lock_guard<std::mutex> l(inj.m); inj.zeroCount8D = 1; }
            const int p = RunLine(10, 120, 9000);
            Report("N5", "doc dem bat thuong", p < 48 || p > 50 + r0over + 2,
                F("in that %d / 50; hien thi %d; bao 'da dat': %s", p, Printed(), CountLogSince(ml, L"đạt số lượng") > 0 ? "CO" : "khong"));
            StopAndSettle();
        }

        std::printf("[N6] Bam DUNG (UI: 'tam dung') khi da in 4/10, roi bam IN lai voi cung muc tieu 10\n");
        {
            Prepare(10); StartJob(10);
            for (int i = 0; i < 4; ++i) { S->Trigger(1); PumpFor(150); }
            PumpFor(400);
            const int first = SimPrints();
            C->StopPrinting();
            PumpUntil([] { return !SimPrinting(); }, 4000);
            PumpFor(800);
            StartJob(10);
            const int second = RunLine(10, 60, 5000);
            Report("N6", "tam dung roi in", first + second > 12, F("lan 1 in %d, lan 2 in %d -> tong %d / muc tieu 10; hien thi %d",
                first, second, first + second, Printed()));
            StopAndSettle();
        }

        // [R57] chuẩn bị N4b: đang in, lần lưu định kỳ cuối có số đã in, sau đó in thêm 3 bản CHƯA được lưu rồi phần mềm "sập"
        std::printf("[N4b] Phan mem TAT DOT NGOT khi dang in (muc tieu 20), may van in; mo lai phan mem\n");
        {
            Prepare(20); StartJob(20);
            for (int i = 0; i < 5; ++i) { S->Trigger(1); PumpFor(550); }
            S->Trigger(3); PumpFor(50);
            std::lock_guard<std::mutex> l(g_saveMu);
            n4bSnap = g_lastSaved;
        }

        ctrl.StopWorkerThread(0);
        Pump();
    }
    if (n4bSnap.jobActive) {   // mở lại phần mềm từ bản lưu cuối (không có lần lưu lúc thoát = sập)
        g_loadData = n4bSnap;
        AppController ctrl2(hwnd); C = &ctrl2;
        ctrl2.SetLastIp(L"127.0.0.1");
        ctrl2.SetAutoReconnectAllowed(true);
        ctrl2.SetPrintMessageName("MSG1");
        ctrl2.LoadPrintDataOnStart();
        ctrl2.StartWorkerThread();
        EnsureConnected();
        const int p = RunLine(10, 80, 6000);
        Report("N4b", "mo lai giua ca", p > 22 || Printed() != p,
            F("ban luu cuoi: da in %u, bo dem may %u; in that %d / 20; hien thi %d; may van in: %s",
                n4bSnap.printedCount, n4bSnap.machineCount, p, Printed(), SimPrinting() ? "CO" : "khong"));
        ctrl2.StopWorkerThread(0);
        Pump();
    }
    else {
        Report("N4b", "mo lai giua ca", true, "khong co ban luu luot in (jobActive = false)");
    }
    fp.Stop();
    DestroyWindow(hwnd);

    std::printf("\n%-6s %-20s %-15s %s\n", "MA", "VAN DE", "KET QUA", "SO LIEU");
    int rep = 0;
    for (auto& r : g_res) {
        std::printf("%-6s %-20s %-15s %s\n", r.id.c_str(), r.what.c_str(), r.reproduced ? "TAI HIEN" : "KHONG TAI HIEN", r.detail.c_str());
        if (r.reproduced && r.id != "R0") ++rep;
    }
    std::printf("\n%d / %d kich ban tai hien duoc van de\n", rep, (int)g_res.size() - 1);
    // [R56] cac muc P1/P2 da sua: tai hien lai = loi hoi quy
    const char* fixed[] = { "D1", "D1c", "D2", "D3a", "D3b", "D3c", "D4a", "D4b", "D5", "D6a", "D6b", "D6c", "T1",
        "N1", "N2", "N4", "N4b", "N5", "N6" };   // [R57] N* da sua
    int regress = 0;
    for (auto& r : g_res) for (auto* f : fixed) if (r.id == f && r.reproduced) { ++regress; std::printf("HOI QUY: %s\n", f); }
    std::printf("%d muc da sua (P1/P2 R56, N* R57) bi tai hien lai\n", regress);
    return regress ? 1 : 0;
}
