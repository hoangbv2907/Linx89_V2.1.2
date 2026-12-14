// [2026-12-10] Test 97D / 141D theo dữ liệu máy in THẬT.
// [2026-12-12 R59] Chuyển thành test HỒI QUY sau khi có hex thật (logs/rci_trace_2026-12-07/12.csv):
//   - 97D 'M' = 'M' + số bản tin 2 byte LSB + n x 41 (3 / 44 / 946 byte)  -> phải đọc đúng
//   - 141D tên toàn 0 = CHỈ 4 byte bộ đếm (không có tên)                   -> phải đọc được bộ đếm
//   - bố cục lạ: báo lỗi, KHÔNG được đọc ra tên sai
//   - ảnh hưởng lên luồng phần mềm: kết nối, poll, IN + tự dừng, chọn bản tin, 97D lỗi/im lặng/trễ
//   - thiết bị nhận TCP nhưng không trả lời RCI: không coi là đã kết nối, không kết nối lại vô hạn
// Chạy: tests\build_tests.bat (cần cổng 127.0.0.1:29043 trống). Trả 1 nếu có CHECK FAIL.
#include "LinxSim.h"
#include "RealTraceFrames.h"
#include <cstdarg>
#include <cstdio>
#include <optional>
#include <sstream>
#include <string>
#include <vector>
#include <functional>
#include "controller/AppController.h"
#include "controller/PrintPersistData.h"
#include "controller/PrintPersistStorage.h"

bool PrintPersistStorage::Save(const PrintPersistData&) { return true; }
std::optional<PrintPersistData> PrintPersistStorage::Load() { return std::nullopt; }

static int g_fail = 0, g_run = 0;
#define CHECK(cond) do { ++g_run; if (!(cond)) { ++g_fail; \
    std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

static Bytes FromHex(const char* s) {
    Bytes b; std::istringstream is(s); std::string t;
    while (is >> t) b.push_back((uint8_t)std::stoul(t, nullptr, 16));
    return b;
}

// ======================= bố cục giả định (để kiểm tra bố cục lạ không bị đọc sai) =======================
static Bytes Hdr(const std::string& nm, size_t size) {
    Bytes h(size, 0);
    h[0] = 0x29; h[2] = 88; h[4] = 6;
    std::copy(nm.begin(), nm.end(), h.begin() + 9);
    const std::string rn = "16 QUALITY";
    std::copy(rn.begin(), rn.end(), h.begin() + 25);
    return h;
}
struct Layout { const char* id; const char* desc; std::function<Bytes(size_t n)> prefix; size_t hdr; Bytes suffix; bool real; };
static Bytes Build(const Layout& L, const std::vector<std::string>& names) {
    Bytes d = L.prefix(names.size());
    for (auto& n : names) { Bytes h = Hdr(n, L.hdr); d.insert(d.end(), h.begin(), h.end()); }
    d.insert(d.end(), L.suffix.begin(), L.suffix.end());
    return d;
}
static std::vector<Layout> Layouts() {
    return {
        { "H1", "'M' + dem 2 byte + 41 (THAT)", [](size_t n) { return Bytes{ 'M', (uint8_t)n, (uint8_t)(n >> 8) }; }, 41, {}, true },
        { "H2", "dem 1 byte + header 43",  [](size_t n) { return Bytes{ (uint8_t)n }; }, 43, {}, false },
        { "H3", "dem 2 byte + header 42",  [](size_t n) { return Bytes{ (uint8_t)n, (uint8_t)(n >> 8) }; }, 42, {}, false },
        { "H4", "khong dem + header 44",   [](size_t)   { return Bytes{}; }, 44, {}, false },
        { "H5", "dem 1 + 41 + 2 byte cuoi", [](size_t n) { return Bytes{ (uint8_t)n }; }, 41, { 0, 0 }, false },
        { "H6", "dem 3 byte + 41",         [](size_t n) { return Bytes{ (uint8_t)n, (uint8_t)(n >> 8), 0 }; }, 41, {}, false },
        { "H7", "dem 2 + 41 + 1 byte cuoi", [](size_t n) { return Bytes{ (uint8_t)n, (uint8_t)(n >> 8) }; }, 41, { 0 }, false },
    };
}
static std::vector<std::string> Names(size_t n) {
    std::vector<std::string> v; for (size_t i = 1; i <= n; ++i) v.push_back("MSG" + std::to_string(i)); return v;
}

// ======================= "UI" cho AppController =======================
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
static int CountLogSince(size_t mark, const std::wstring& sub) {
    int n = 0; for (size_t i = mark; i < g.logs.size(); ++i) if (g.logs[i].text.find(sub) != std::wstring::npos) ++n; return n;
}
static bool SawConnSince(size_t mark, bool v) { for (size_t i = mark; i < g.conn.size(); ++i) if (g.conn[i] == v) return true; return false; }

static std::mutex g_tm;
static std::vector<std::pair<long long, uint8_t>> g_times;
static long long FirstAfter(uint8_t c, long long t) {
    std::lock_guard<std::mutex> l(g_tm);
    for (auto& p : g_times) if (p.second == c && p.first >= t) return p.first;
    return -1;
}
static int CountCmd(uint8_t c, long long a, long long b) {
    std::lock_guard<std::mutex> l(g_tm); int n = 0;
    for (auto& p : g_times) if (p.second == c && p.first >= a && p.first <= b) ++n; return n;
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);

    // ================= PHẦN 1: RciClient + khung THẬT =================
    std::printf("=== PHAN 1: RciClient voi khung tra loi THAT (rci_trace 12/12) ===\n");
    {
        FakePrinter fp;
        std::mutex mu; Bytes wire61, wire8D;
        fp.handler = [&](uint8_t cmd, const Bytes&) -> Reply {
            Reply r;
            std::lock_guard<std::mutex> l(mu);
            if (cmd == 0x61) r.wire = wire61;
            else if (cmd == 0x8D) r.wire = wire8D;
            else if (cmd == 0x14) r.wire = MakeReply(true, 0, 0, 0x14, { 0, 2, 0x40, 0, 0, 0 });
            else r.wire = MakeReply(true, 0, 0, cmd);
            return r;
        };
        if (!fp.Start()) { std::printf("khong khoi dong duoc may in gia\n"); return 2; }
        std::vector<std::wstring> logs;
        RciClient c;
        c.SetMessageCallback([&](const std::wstring& m, int) { logs.push_back(m); });
        CHECK(c.Connect(L"127.0.0.1", fp.port, 2000));

        auto list = [&](const Bytes& w, std::vector<std::string>& out) {
            { std::lock_guard<std::mutex> l(mu); wire61 = w; }
            return c.RequestMessageList(out, 1000);
        };
        std::vector<std::string> out;
        // 23 bản tin (946 byte)
        bool ok = list(FromHex(kReal97D_23), out);
        std::printf("  97D that 946 byte: %s, %zu ban tin; dau '%s', cuoi '%s'\n", ok ? "OK" : "LOI", out.size(),
            out.empty() ? "" : out.front().c_str(), out.empty() ? "" : out.back().c_str());
        CHECK(ok && out.size() == 23);
        CHECK(!out.empty() && out.front() == "25 High Test Me" && out.back() == "16 High Test Me");
        CHECK(std::find(out.begin(), out.end(), "TEST") != out.end());
        CHECK(std::find(out.begin(), out.end(), "B n tin_18") != out.end());
        // 1 bản tin (44 byte)
        ok = list(FromHex(kReal97D_1), out);
        std::printf("  97D that  44 byte: %s, %zu ban tin '%s'\n", ok ? "OK" : "LOI", out.size(), out.empty() ? "" : out[0].c_str());
        CHECK(ok && out.size() == 1 && out[0] == "B n tin_1");
        // 0 bản tin (3 byte 'M' 00 00 - nhật ký 07/12 13:46)
        ok = list(MakeReply(true, 0, 0, 0x61, { 'M', 0, 0 }), out);
        std::printf("  97D that   3 byte: %s, %zu ban tin\n", ok ? "OK" : "LOI", out.size());
        CHECK(ok && out.empty());
        // 141D thật: chỉ 4 byte bộ đếm
        { std::lock_guard<std::mutex> l(mu); wire8D = FromHex(kReal141D_20); }
        uint32_t cnt = 0; std::string nm = "x";
        ok = c.RequestMessagePrintCount(cnt, nm, "", 500);
        std::printf("  141D that 4 byte: %s, bo dem %u, ten '%s'\n", ok ? "OK" : "LOI", cnt, nm.c_str());
        CHECK(ok && cnt == 20 && nm.empty());
        // 141D kiểu tài liệu (4 + tên 16) vẫn đọc được
        { Bytes d{ 0x1B, 0x02, 0x01, 0x00 }; std::string n = "JOB00001"; n.resize(16, '\0'); d.insert(d.end(), n.begin(), n.end());
          std::lock_guard<std::mutex> l(mu); wire8D = MakeReply(true, 0, 0, 0x8D, d); }
        ok = c.RequestMessagePrintCount(cnt, nm, "", 500);
        CHECK(ok && cnt == 0x0001021B && nm == "JOB00001");
        // 141D thiếu dữ liệu (< 4 byte) -> lỗi rõ ràng
        { std::lock_guard<std::mutex> l(mu); wire8D = MakeReply(true, 0, 0, 0x8D, { 1, 2 }); }
        logs.clear();
        CHECK(!c.RequestMessagePrintCount(cnt, nm, "", 500));
        CHECK(std::any_of(logs.begin(), logs.end(), [](const std::wstring& s) { return s.find(L"141D") != std::wstring::npos; }));

        // [2026-12-13 R59] Biên 141D: 0 / 3 byte -> lỗi; 4 + tên ngắn (< 16) -> đọc tên đến byte 0; 4 + 20 byte -> tên tối đa 16
        { std::lock_guard<std::mutex> l(mu); wire8D = MakeReply(true, 0, 0, 0x8D, {}); }
        CHECK(!c.RequestMessagePrintCount(cnt, nm, "", 500));
        { std::lock_guard<std::mutex> l(mu); wire8D = MakeReply(true, 0, 0, 0x8D, { 1, 2, 3 }); }
        CHECK(!c.RequestMessagePrintCount(cnt, nm, "", 500));
        { std::lock_guard<std::mutex> l(mu); wire8D = MakeReply(true, 0, 0, 0x8D, { 7, 0, 0, 0, 'A', 'B', 'C', 0, 0 }); }
        ok = c.RequestMessagePrintCount(cnt, nm, "", 500);
        std::printf("  141D 4 + ten ngan 5 byte: %s, bo dem %u, ten '%s'\n", ok ? "OK" : "LOI", cnt, nm.c_str());
        CHECK(ok && cnt == 7 && nm == "ABC");
        { Bytes d{ 9, 0, 0, 0 }; const std::string n = "0123456789ABCDEFGHIJ"; d.insert(d.end(), n.begin(), n.end());
          std::lock_guard<std::mutex> l(mu); wire8D = MakeReply(true, 0, 0, 0x8D, d); }
        ok = c.RequestMessagePrintCount(cnt, nm, "", 500);
        CHECK(ok && cnt == 9 && nm == "0123456789ABCDEF");

        // [2026-12-13 R59] Biên 97D
        const Layout realL = Layouts()[0];
        // dữ liệu rỗng -> không có bản tin, không lỗi
        ok = list(MakeReply(true, 0, 0, 0x61, {}), out);
        CHECK(ok && out.empty());
        // 'M' báo 2 bản tin nhưng chỉ có 1 header (44 byte) -> lỗi, không đọc ra tên
        { Bytes d = Build(realL, Names(1)); d[1] = 2; logs.clear();
          ok = list(MakeReply(true, 0, 0, 0x61, d), out);
          std::printf("  97D 'M' dem 2 nhung 1 header (%zu byte): %s\n", d.size(), ok ? "DOC (SAI)" : "bao loi");
          CHECK(!ok && out.empty());
          CHECK(std::any_of(logs.begin(), logs.end(), [](const std::wstring& s) { return s.find(L"97D") != std::wstring::npos; })); }
        // khung thật 23 bản tin bị cắt 1 byte cuối (945 byte) / thừa 1 byte (947 byte) -> lỗi
        { Bytes d = Build(realL, Names(23)); d.pop_back();
          ok = list(MakeReply(true, 0, 0, 0x61, d), out);
          CHECK(!ok && out.empty());
          d = Build(realL, Names(23)); d.push_back(0);
          ok = list(MakeReply(true, 0, 0, 0x61, d), out);
          CHECK(!ok && out.empty()); }
        // Va chạm bố cục: byte đầu = 77 = 'M'. Kiểu "đếm 1 byte" có 77 bản tin (3158 byte) phải đọc theo kiểu đếm 1 byte,
        // không bị nhánh 'M' (máy thật) bắt nhầm; tương tự kiểu "đếm 2 byte" có 77 bản tin (3159 byte).
        { const auto n77 = Names(77);
          Layout one{ "C1", "dem 1 byte + 41", [](size_t n) { return Bytes{ (uint8_t)n }; }, 41, {}, false };
          Bytes d = Build(one, n77);
          ok = list(MakeReply(true, 0, 0, 0x61, d), out);
          std::printf("  97D dem 1 byte, 77 ban tin (byte dau 'M', %zu byte): %s, %zu ban tin\n", d.size(), ok ? "OK" : "LOI", out.size());
          CHECK(d[0] == 'M' && ok && out == n77);
          Layout two{ "C2", "dem 2 byte + 41", [](size_t n) { return Bytes{ (uint8_t)n, (uint8_t)(n >> 8) }; }, 41, {}, false };
          d = Build(two, n77);
          ok = list(MakeReply(true, 0, 0, 0x61, d), out);
          CHECK(d[0] == 'M' && ok && out == n77);
          // và định dạng thật với 77 bản tin vẫn đọc đúng
          d = Build(realL, n77);
          ok = list(MakeReply(true, 0, 0, 0x61, d), out);
          CHECK(ok && out == n77); }

        // Bố cục lạ: được phép báo lỗi nhưng KHÔNG được đọc ra tên sai; kênh không lệch cặp
        std::printf("\n  %-3s %-30s %-3s %-5s %-10s %-4s\n", "id", "bo cuc", "n", "byte", "ket qua", "ms");
        for (const auto& L : Layouts()) {
            for (size_t n : { (size_t)1, (size_t)2, (size_t)3 }) {
                const auto expect = Names(n);
                const Bytes d = Build(L, expect);
                const long long t0 = Now();
                ok = list(MakeReply(true, 0, 0, 0x61, d), out);
                const long long dt = Now() - t0;
                PrinterStatus s = c.RequestStatusEx();
                const bool right = ok && out == expect;
                std::printf("  %-3s %-30s %-3zu %-5zu %-10s %-4lld\n", L.id, L.desc, n, d.size(), right ? "doc dung" : (ok ? "SAI TEN" : "bao loi"), dt);
                if (L.real) CHECK(right);
                CHECK(!ok || right);       // không bao giờ đọc ra tên sai
                CHECK(dt < 500 && s.valid);
            }
        }
        std::printf("\n");
        c.Disconnect();
        fp.Stop();
    }

    // ================= PHẦN 2: AppController (luồng thật) + LinxSim (định dạng thật) =================
    std::printf("=== PHAN 2: luong phan mem (AppController + LinxSim dinh dang that, cong %d) ===\n", (int)kRciDefaultPort);
    WNDCLASSW wc{}; wc.lpfnWndProc = Proc; wc.hInstance = GetModuleHandle(nullptr); wc.lpszClassName = L"Linx97DTestWnd";
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowExW(0, L"Linx97DTestWnd", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, nullptr);

    LinxSim sim;
    FakePrinter fp;
    // 97D: 0 = LinxSim (định dạng thật), 1 = khung thật 23 bản tin, 2 = NAK 0x11, 3 = không trả lời,
    //      4 = trả lời trễ 3500 ms, 5 = bố cục lạ (H2, không đọc được)
    std::atomic<int> mode61{ 0 };
    std::atomic<bool> allSilent{ false };   // thiết bị nhận TCP nhưng không trả lời bất kỳ lệnh RCI nào
    fp.handler = [&](uint8_t cmd, const Bytes& f) -> Reply {
        { std::lock_guard<std::mutex> l(g_tm); g_times.push_back({ Now(), cmd }); }
        if (allSilent) { Reply r; r.none = true; return r; }
        if (cmd == 0x61) {
            Reply r;
            switch (mode61.load()) {
            case 1: r.wire = FromHex(kReal97D_23); return r;
            case 2: r.wire = MakeReply(false, 0, 0x11, 0x61); return r;
            case 3: r.none = true; return r;
            case 4: r = sim.Handle(cmd, f); r.delayMs = 3500; return r;
            case 5: r.wire = MakeReply(true, 0, 0, 0x61, Build(Layouts()[1], Names(1))); return r;
            default: break;
            }
        }
        return sim.Handle(cmd, f);
    };
    if (!fp.Start(kRciDefaultPort)) { std::printf("KHONG CHAY DUOC: cong %d dang bi chiem\n", (int)kRciDefaultPort); return 2; }

    {
        AppController ctrl(hwnd);
        ctrl.SetLastIp(L"127.0.0.1");
        ctrl.SetAutoReconnectAllowed(true);
        ctrl.StartWorkerThread();

        struct Conn { long long t61 = -1, t9D = -1; bool ok = false; size_t mark = 0; };
        auto Reconnect = [&](int m) -> Conn {
            Conn r;
            if (ctrl.IsConnected()) { ctrl.Disconnect(); PumpUntil([&] { return !ctrl.IsConnected(); }, 3000); PumpFor(300); }
            r.mark = g.conn.size();
            sim.With([](LinxSim& s) { s.jetState = 0; s.printState = 2; s.pStatus = 0; s.errorMask = 0; s.knownMessage = "MSG1"; return 0; });
            mode61 = m;
            const long long t0 = Now();
            ctrl.SetAutoReconnectAllowed(true);
            ctrl.Connect(L"127.0.0.1");
            r.ok = PumpUntil([&] { return ctrl.IsConnected(); }, 8000)
                && PumpUntil([&] { return FirstAfter(0x9D, t0) >= 0; }, 10000);
            PumpUntil([] { return LastStatus(PrinterStateType::Ready); }, 3000);
            r.t61 = FirstAfter(0x61, t0); r.t9D = FirstAfter(0x9D, t0);
            return r;
        };
        auto Msgs = [] { return g.states.empty() ? std::vector<std::wstring>{} : g.states.back().messages; };
        const std::wstring kFail = L"Không đọc được danh sách bản tin";
        const std::wstring kNoCount = L"Không đọc được bộ đếm", kWrongMsg = L"khác bản tin đã chọn", kNoRci = L"KHÔNG trả lời lệnh RCI";

        // --- A1: kết nối, 97D trả khung thật 23 bản tin ---
        {
            const size_t ml = g.logs.size();
            Conn a = Reconnect(1);
            PumpFor(500);
            const long long w0 = Now(); PumpFor(1000);
            const int polls = CountCmd(0x14, w0, Now());
            std::printf("  A1 97D that 23 ban tin: danh sach %zu; log loi: %d; 97D->157D %lld ms; poll 14H/1s: %d\n",
                Msgs().size(), CountLogSince(ml, kFail), a.t9D - a.t61, polls);
            CHECK(a.ok && Msgs().size() == 23 && CountLogSince(ml, kFail) == 0);
            CHECK(ctrl.IsConnected() && !SawConnSince(a.mark, false) && polls >= 3);
        }
        // --- A0: LinxSim (định dạng thật 'M' + 2 byte) ---
        long long cost0 = 0;
        {
            Conn a = Reconnect(0);
            cost0 = a.t9D - a.t61;
            std::printf("  A0 LinxSim: danh sach %zu ban tin; chon mac dinh '%ls'\n", Msgs().size(),
                g.states.empty() ? L"" : g.states.back().selectedMessage.c_str());
            CHECK(a.ok && Msgs().size() == 2);
        }
        // --- A2: IN + tự dừng khi đủ với 141D chỉ 4 byte (trước R59: bị chặn) ---
        {
            ctrl.SetPrintMessageName("MSG1");
            sim.With([](LinxSim& s) { s.jetState = 0; s.printState = 2; s.knownMessage = "MSG1"; return 0; });
            PumpUntil([] { return LastStatus(PrinterStateType::Ready); }, 3000);
            const size_t ml = g.logs.size();
            ctrl.SetCount(5);
            PumpUntil([] { return !g.states.empty() && g.states.back().targetCount == 5; }, 3000);
            PumpFor(200);
            ctrl.StartPrinting(L"ABC", 5);
            const bool started = PumpUntil([&] { return sim.With([](LinxSim& s) { return s.printState == 4; }); }, 6000);
            for (int i = 0; i < 12 && sim.With([](LinxSim& s) { return s.printState == 4; }); ++i) { sim.Trigger(1); PumpFor(150); }
            PumpFor(800);
            const int real = sim.With([](LinxSim& s) { return s.prints; });
            const bool stopped = sim.With([](LinxSim& s) { return s.printState != 4; });
            std::printf("  A2 IN (141D 4 byte): bat dau %s; in that %d/5; tu dung: %s; log 'khong doc duoc bo dem': %d\n",
                started ? "CO" : "KHONG", real, stopped ? "CO" : "khong", CountLogSince(ml, L"Không đọc được bộ đếm"));
            CHECK(started && stopped && real >= 5 && real <= 6);
            CHECK(CountLogSince(ml, kNoCount) == 0);
            // dừng tay giữa chừng rồi IN lại cùng nội dung -> in tiếp (máy không trả tên: so theo bản tin đã tải)
            ctrl.SetCount(6);
            PumpUntil([] { return !g.states.empty() && g.states.back().targetCount == 6; }, 3000);
            PumpFor(200);
            ctrl.StartPrinting(L"ABC", 6);
            PumpUntil([&] { return sim.With([](LinxSim& s) { return s.printState == 4; }); }, 6000);
            for (int i = 0; i < 2; ++i) { sim.Trigger(1); PumpFor(200); }
            PumpFor(500);
            ctrl.StopPrinting();
            PumpUntil([&] { return sim.With([](LinxSim& s) { return s.printState != 4; }); }, 4000);
            PumpFor(500);
            const size_t m2 = g.logs.size();
            ctrl.StartPrinting(L"ABC", 6);
            const bool resumed = PumpUntil([&] { return CountLogSince(m2, L"In tiếp") > 0; }, 6000);
            for (int i = 0; i < 10 && sim.With([](LinxSim& s) { return s.printState == 4; }); ++i) { sim.Trigger(1); PumpFor(150); }
            PumpFor(800);
            const int shown = g.states.empty() ? -1 : (int)g.states.back().printedCount;
            std::printf("     dung giua chung (2/6) roi IN lai: in tiep %s; hien thi %d/6; may dung: %s\n", resumed ? "CO" : "KHONG", shown,
                sim.With([](LinxSim& s) { return s.printState != 4; }) ? "CO" : "khong");
            CHECK(resumed && shown >= 6 && shown <= 7);
        }
        // --- A3: chọn bản tin -> không báo "máy báo bản tin hiện hành khác" sai ---
        {
            const size_t m0 = g.logs.size();
            ctrl.SelectMessage(L"MSG2");
            const bool ok = PumpUntil([&] { return CountLogSince(m0, L"Đã chọn bản tin 'MSG2'") > 0; }, 4000);
            std::printf("  A3 chon 'MSG2': %s; canh bao sai 'ban tin hien hanh khac': %d\n", ok ? "OK" : "THAT BAI", CountLogSince(m0, L"khác bản tin đã chọn"));
            CHECK(ok && CountLogSince(m0, kWrongMsg) == 0);
            ctrl.SelectMessage(L"MSG1");
            PumpUntil([&] { return CountLogSince(m0, L"Đã chọn bản tin 'MSG1'") > 0; }, 4000);
        }
        // --- A4: 97D bố cục lạ -> báo lỗi, không treo, giữ kết nối ---
        {
            const size_t ml = g.logs.size();
            Conn a = Reconnect(5);
            PumpFor(500);
            const long long t0 = Now();
            const size_t m1 = g.logs.size();
            for (int i = 0; i < 5; ++i) ctrl.RefreshMessageList();
            const bool done = PumpUntil([&] { return CountLogSince(m1, kFail) >= 5; }, 5000);
            std::printf("  A4 97D bo cuc la: log loi %d; Lam moi x5 %s sau %lld ms; ket noi: %s; danh sach cu con hien: %zu\n",
                CountLogSince(ml, kFail), done ? "5 lan bao loi" : "THIEU", Now() - t0, ctrl.IsConnected() ? "CO" : "khong", Msgs().size());
            CHECK(a.ok && done && !SawConnSince(a.mark, false));
        }
        // --- A5: 97D NAK ---
        {
            const size_t ml = g.logs.size();
            Conn a = Reconnect(2);
            PumpFor(300);
            std::printf("  A5 97D NAK 0x11: log loi %d; 97D->157D %lld ms\n", CountLogSince(ml, kFail), a.t9D - a.t61);
            CHECK(a.ok && ctrl.IsConnected() && a.t9D - a.t61 < cost0 + 200);
        }
        // --- A6: 97D im lặng -> worker chỉ treo ~1 s (R59: 3000 -> 1000 ms) ---
        {
            Conn a = Reconnect(3);
            const long long cost = a.t9D - a.t61;
            PumpFor(500);
            std::printf("  A6 97D khong tra loi: 97D->157D %lld ms (truoc R59 ~3000)\n", cost);
            CHECK(a.ok && ctrl.IsConnected() && cost < 1500);
        }
        // --- A7: 97D trả lời trễ 3500 ms -> khung cũ bị bỏ qua, lệnh sau vẫn đúng ---
        {
            Conn a = Reconnect(4);
            PumpFor(4500);
            const bool field = !g.states.empty() && g.states.back().remoteFieldMax > 0;
            std::printf("  A7 97D tre 3500 ms: doc 157D sau do: %s; mat ket noi: %s\n", field ? "dung" : "LOI", SawConnSince(a.mark, false) ? "CO" : "khong");
            CHECK(a.ok && ctrl.IsConnected() && field && !SawConnSince(a.mark, false));
        }
        // --- A8: thiết bị nhận TCP nhưng KHÔNG trả lời RCI (trace 12/12: 192.168.0.1) ---
        {
            mode61 = 0;
            ctrl.Disconnect(); PumpUntil([&] { return !ctrl.IsConnected(); }, 3000); PumpFor(300);
            const size_t ml = g.logs.size(), mc = g.conn.size();
            allSilent = true;
            const long long t0 = Now();
            ctrl.SetAutoReconnectAllowed(true);
            ctrl.Connect(L"127.0.0.1");
            PumpFor(15000);
            allSilent = false;
            const int reconn = CountLogSince(ml, L"Tự động reconnect");
            const int c98 = CountCmd(0x98, t0, Now()), c61 = CountCmd(0x61, t0, Now()), c9D = CountCmd(0x9D, t0, Now());
            const bool everConn = SawConnSince(mc, true);
            std::printf("  A8 TCP nhan nhung im lang (15 s): bao ket noi: %s; tu ket noi lai: %d lan; gui 152D/97D/157D: %d/%d/%d; log ro rang: %s\n",
                everConn ? "CO" : "khong", reconn, c98, c61, c9D, CountLogSince(ml, L"KHÔNG trả lời lệnh RCI") ? "CO" : "khong");
            CHECK(!everConn && !ctrl.IsConnected());
            CHECK(reconn <= 1);                          // trước R59: lặp vô hạn ~12 s/lần
            CHECK(c98 == 0 && c61 == 0 && c9D == 0);     // không chạy chuỗi lệnh kết nối (trước R59: treo ~8,5 s/vòng)
            CHECK(CountLogSince(ml, kNoRci) > 0);
            // máy trả lời lại -> kết nối bình thường
            ctrl.Connect(L"127.0.0.1");
            CHECK(PumpUntil([&] { return ctrl.IsConnected(); }, 8000));
        }

        mode61 = 0;
        ctrl.Disconnect();
        PumpUntil([&] { return !ctrl.IsConnected(); }, 3000);
        ctrl.StopWorkerThread(3000);
    }
    fp.Stop();

    std::printf("\nTong: %d kiem tra, %d FAIL\n", g_run, g_fail);
    return g_fail ? 1 : 0;
}
