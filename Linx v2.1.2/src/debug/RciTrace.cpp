// [2026-12-04 R55] Debug: ghi dữ liệu gửi/nhận RCI. Xem mô tả trong include/debug/RciTrace.h
#include "debug/RciTrace.h"
#include "settings/AppPaths.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cwchar>

namespace fs = std::filesystem;

namespace {

std::string ToUtf8(const std::wstring& w) {
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

std::wstring FromUtf8(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

std::wstring NowText(std::wstring* dayOut) {
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t b[40];
    swprintf_s(b, L"%04u-%02u-%02u %02u:%02u:%02u.%03u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    if (dayOut) *dayOut = std::wstring(b, 10);
    return b;
}

std::wstring HexByte(uint8_t v) {
    wchar_t b[4];
    swprintf_s(b, L"%02X", v);
    return b;
}

// Bỏ ký tự " và xuống dòng để ô CSV luôn nằm trong một cặp nháy.
std::wstring CsvCell(const std::wstring& s) {
    std::wstring o = L"\"";
    for (wchar_t c : s) o += (c == L'"' ? L'\'' : (c == L'\r' || c == L'\n') ? L' ' : c);
    return o + L"\"";
}

std::vector<std::wstring> SplitCsv(const std::wstring& line) {
    std::vector<std::wstring> out;
    std::wstring cur;
    bool q = false;
    for (wchar_t c : line) {
        if (c == L'"') { q = !q; continue; }
        if (c == L',' && !q) { out.push_back(cur); cur.clear(); continue; }
        cur += c;
    }
    out.push_back(cur);
    return out;
}

} // namespace

RciTrace& RciTrace::Instance() {
    static RciTrace inst;
    return inst;
}

void RciTrace::SetEnabled(bool on) {
    std::lock_guard<std::mutex> lk(mtx_);
    if (on == enabled_.load()) return;
    poll_.clear();          // bật lại: lần polling đầu tiên luôn được ghi
    enabled_.store(on);
    Entry e;
    e.time = NowText(nullptr);
    e.cmd = 0xFF;
    e.tx = true;
    e.note = on ? L"=== BẬT ghi dữ liệu gửi/nhận ===" : L"=== TẮT ghi dữ liệu gửi/nhận ===";
    Push(e);
    WriteFile(ring_.back());
    if (!on && file_.is_open()) file_.close();
}

uint8_t RciTrace::CommandOf(const std::vector<uint8_t>& f) {
    // ESC STX/SOH cmd ...  (cmd 0x1B được gửi thành ESC ESC)
    if (f.size() >= 3 && f[0] == 0x1B && (f[1] == 0x02 || f[1] == 0x01)) return f[2];
    return 0xFF;
}

std::wstring RciTrace::CommandName(uint8_t c) {
    switch (c) {
    case 0x0F: return L"Start Jet (15D)";
    case 0x10: return L"Stop Jet (16D)";
    case 0x11: return L"Start Print (17D)";
    case 0x12: return L"Stop Print (18D)";
    case 0x14: return L"Request Status (20D)";
    case 0x1D: return L"Download Remote Field (29D)";
    case 0x1E: return L"Load Message (30D)";
    case 0x61: return L"Request Data Directory (97D)";
    case 0x8C: return L"Set Message Print Count (140D)";
    case 0x8D: return L"Request Message Print Count (141D)";
    case 0x98: return L"Request Serial Number (152D)";
    case 0x9D: return L"Request Remote Field Data (157D)";
    case 0x9E: return L"Download Remote Field Data (158D)";
    case 0xAE: return L"Enhanced Error Request (174D)";   // [2026-12-13 R60]
    case 0xFF: return L"";
    default:   return L"Lệnh " + HexByte(c) + L"H";
    }
}

std::wstring RciTrace::Hex(const std::vector<uint8_t>& b) {
    std::wstring s;
    s.reserve(b.size() * 3);
    for (size_t i = 0; i < b.size(); ++i) {
        if (i) s += L' ';
        s += HexByte(b[i]);
    }
    return s;
}

std::wstring RciTrace::DescribeReply(const std::vector<uint8_t>& rx) {
    if (rx.empty()) return L"không có trả lời";
    // bỏ ESC đôi trong phần thân để đọc đúng P/C/CMD/mã lỗi
    std::vector<uint8_t> u;
    for (size_t i = 2; i < rx.size(); ++i) {
        if (rx[i] == 0x1B) {
            if (i + 1 < rx.size() && rx[i + 1] == 0x1B) { u.push_back(0x1B); ++i; continue; }
            break;   // ESC ETX: hết thân khung
        }
        u.push_back(rx[i]);
    }
    if (rx.size() < 2 || rx[0] != 0x1B || (rx[1] != 0x06 && rx[1] != 0x15)) return L"khung trả lời không hợp lệ";
    const bool ack = rx[1] == 0x06;
    std::wstring s = ack ? L"ACK" : L"NAK";
    if (u.size() >= 2) s += L" P=" + HexByte(u[0]) + L" C=" + HexByte(u[1]);
    if (!ack && u.size() >= 4) s += L" mã lỗi=" + std::to_wstring(u[3]);
    if (u.size() > 3 && ack) s += L" dữ liệu " + std::to_wstring(u.size() - 3) + L" byte";
    return s;
}

std::wstring RciTrace::FormatLine(const Entry& e) {
    std::wstring t = e.time.size() > 11 ? e.time.substr(11) : e.time;
    if (e.cmd == 0xFF && e.bytes == 0) return t + L"  " + e.note;
    std::wstring s = t + (e.tx ? L"  TX >>  " : L"  RX <<  ");
    std::wstring name = CommandName(e.cmd);
    s += name.empty() ? L"?" : name;
    s += L"  [" + std::to_wstring(e.bytes) + L" byte]";
    if (!e.note.empty()) s += L"  " + e.note;
    if (!e.hex.empty()) s += L"\r\n            " + e.hex;
    return s;
}

void RciTrace::Push(Entry e) {
    e.seq = ++seq_;
    ring_.push_back(std::move(e));
    while (ring_.size() > kRingMax) ring_.pop_front();
}

void RciTrace::Record(const std::vector<uint8_t>& tx, const std::vector<uint8_t>& rx, bool ok, int elapsedMs) {
    if (!enabled_.load(std::memory_order_relaxed)) return;
    const uint8_t cmd = CommandOf(tx);
    std::lock_guard<std::mutex> lk(mtx_);
    if (!enabled_.load()) return;

    std::wstring skippedNote;
    if (IsPollCommand(cmd)) {
        PollState& p = poll_[cmd];
        if (p.has && p.tx == tx && p.rx == rx && p.ok == ok) {   // giống lần trước: chỉ đếm
            ++p.skipped;
            ++suppressedTotal_;
            return;
        }
        if (p.skipped) skippedNote = L"(bỏ qua " + std::to_wstring(p.skipped) + L" lần hỏi giống trước) ";
        p.has = true; p.tx = tx; p.rx = rx; p.ok = ok; p.skipped = 0;
    }

    const std::wstring now = NowText(nullptr);
    Entry t;
    t.time = now; t.tx = true; t.cmd = cmd; t.hex = Hex(tx); t.bytes = tx.size();
    t.note = skippedNote;
    Push(t);
    WriteFile(ring_.back());

    Entry r;
    r.time = now; r.tx = false; r.cmd = cmd; r.hex = Hex(rx); r.bytes = rx.size();
    r.note = DescribeReply(rx) + L", sau " + std::to_wstring(elapsedMs) + L" ms";
    if (!ok) r.note += rx.empty() ? L" — LỖI: timeout / mất kết nối" : L" — LỖI";
    Push(r);
    WriteFile(ring_.back());
}

std::vector<RciTrace::Entry> RciTrace::Since(uint64_t afterSeq, size_t maxCount) const {
    std::lock_guard<std::mutex> lk(mtx_);
    std::vector<Entry> out;
    auto it = std::find_if(ring_.begin(), ring_.end(), [&](const Entry& e) { return e.seq > afterSeq; });
    const size_t n = (size_t)std::distance(it, ring_.end());
    if (n > maxCount) it += (n - maxCount);
    out.assign(it, ring_.end());
    return out;
}

void RciTrace::ClearMemory() {
    std::lock_guard<std::mutex> lk(mtx_);
    ring_.clear();
}

uint64_t RciTrace::SuppressedCount() const {
    std::lock_guard<std::mutex> lk(mtx_);
    return suppressedTotal_;
}

fs::path RciTrace::FileForDay(const std::wstring& day) {
    return LinxLogDir() / (L"rci_trace_" + day + L".csv");
}

void RciTrace::WriteFile(const Entry& e) {
    std::wstring day = e.time.substr(0, 10);
    if (!file_.is_open() || day != fileDay_) {
        if (file_.is_open()) file_.close();
        const fs::path p = FileForDay(day);
        std::error_code ec;
        const bool isNew = !fs::exists(p, ec);
        file_.open(p, std::ios::binary | std::ios::app);
        if (!file_) return;
        fileDay_ = day;
        if (isNew) {
            file_ << "\xEF\xBB\xBF";
            file_ << ToUtf8(L"Thời gian,Hướng,Lệnh,Tên lệnh,Số byte,Dữ liệu (hex),Ghi chú\r\n");
            Cleanup();
        }
    }
    std::wstring line = e.time + L"," + (e.cmd == 0xFF && e.bytes == 0 ? L"" : (e.tx ? L"TX" : L"RX")) + L"," +
        (e.cmd == 0xFF ? L"" : HexByte(e.cmd)) + L"," + CsvCell(CommandName(e.cmd)) + L"," +
        std::to_wstring(e.bytes) + L"," + CsvCell(e.hex) + L"," + CsvCell(e.note) + L"\r\n";
    file_ << ToUtf8(line);
    file_.flush();
}

void RciTrace::SetRetention(int keepDays) {
    std::lock_guard<std::mutex> lk(mtx_);
    keepDays_ = keepDays < 1 ? 1 : keepDays;
    Cleanup();
}

void RciTrace::Cleanup() {
    std::error_code ec;
    const auto cutoff = fs::file_time_type::clock::now() - std::chrono::hours(24LL * keepDays_);
    for (const auto& e : fs::directory_iterator(LinxLogDir(), ec)) {
        const std::wstring n = e.path().filename().wstring();
        if (n.rfind(L"rci_trace_", 0) != 0 || e.path().extension() != L".csv") continue;
        if (n.find(fileDay_.empty() ? L"\x1" : fileDay_) != std::wstring::npos) continue;   // không xóa file đang ghi
        std::error_code ec2;
        if (fs::last_write_time(e.path(), ec2) < cutoff && !ec2) fs::remove(e.path(), ec2);
    }
}

std::vector<std::wstring> RciTrace::ListDays() {
    std::vector<std::wstring> out;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(LinxLogDir(), ec)) {
        const std::wstring n = e.path().filename().wstring();   // rci_trace_YYYY-MM-DD.csv
        if (n.size() == 24 && n.rfind(L"rci_trace_", 0) == 0 && e.path().extension() == L".csv")
            out.push_back(n.substr(10, 10));
    }
    std::sort(out.rbegin(), out.rend());
    return out;
}

std::vector<RciTrace::Entry> RciTrace::LoadDay(const std::wstring& day) {
    std::vector<Entry> out;
    std::ifstream f(FileForDay(day), std::ios::binary);
    if (!f) return out;
    std::string line;
    bool first = true;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (first) { first = false; continue; }   // dòng tiêu đề (có BOM)
        if (line.empty()) continue;
        auto c = SplitCsv(FromUtf8(line));
        if (c.size() < 7) continue;
        Entry e;
        e.time = c[0];
        e.tx = c[1] != L"RX";
        e.cmd = c[2].empty() ? 0xFF : (uint8_t)wcstoul(c[2].c_str(), nullptr, 16);
        e.bytes = (size_t)_wtoi(c[4].c_str());
        e.hex = c[5];
        e.note = c[6];
        e.seq = out.size() + 1;
        out.push_back(std::move(e));
    }
    return out;
}
