// [2026-12-04 R55] Debug: ghi lại dữ liệu GỬI (TX) / NHẬN (RX) của giao thức RCI.
//  - Bật/tắt bằng nút ON/OFF trong ⚙ Cài đặt › Debug (mặc định TẮT, không lưu qua lần chạy sau).
//  - Mỗi giao dịch (1 khung gửi + 1 khung trả lời) được:
//      + đưa vào bộ đệm vòng trong RAM (cửa sổ "Debug RCI" đọc ra để hiển thị trực tiếp),
//      + ghi vào %LOCALAPPDATA%\LinxController\logs\rci_trace_YYYY-MM-DD.csv (UTF-8 có BOM) để đọc lại.
//  - Lệnh hỏi định kỳ (Polling: 14H trạng thái, 8DH số lượng đã in) CHỈ được ghi khi dữ liệu trả lời
//    khác lần trước; số lần giống nhau bị bỏ qua được ghi chú ở dòng kế tiếp.
//  - Khi TẮT: RciClient chỉ kiểm tra một cờ atomic, không tốn thêm thời gian.
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <vector>

class RciTrace {
public:
    struct Entry {
        uint64_t seq = 0;          // số thứ tự tăng dần (cửa sổ trực tiếp dùng để lấy phần mới)
        std::wstring time;         // YYYY-MM-DD HH:MM:SS.mmm
        bool tx = true;            // true = gửi đi, false = nhận về
        uint8_t cmd = 0xFF;        // mã lệnh
        std::wstring hex;          // dữ liệu thô (hex, cách nhau 1 khoảng trắng)
        size_t bytes = 0;          // số byte
        std::wstring note;         // ghi chú: ACK/NAK, C-STATUS, thời gian phản hồi, số lần bỏ qua...
    };

    static RciTrace& Instance();

    void SetEnabled(bool on);
    bool Enabled() const { return enabled_.load(std::memory_order_relaxed); }

    // Ghi một giao dịch. rx rỗng = không nhận được trả lời (timeout / mất kết nối). elapsedMs: thời gian chờ trả lời.
    void Record(const std::vector<uint8_t>& tx, const std::vector<uint8_t>& rx, bool ok, int elapsedMs);

    // Các dòng có seq > afterSeq (tối đa maxCount dòng mới nhất).
    std::vector<Entry> Since(uint64_t afterSeq, size_t maxCount = 2000) const;
    void ClearMemory();                    // xóa bộ đệm RAM (không xóa file)

    // File đã lưu
    void SetRetention(int keepDays);       // xóa rci_trace_*.csv cũ hơn keepDays ngày
    static std::vector<std::wstring> ListDays();                 // các ngày có file, mới nhất trước (YYYY-MM-DD)
    static std::filesystem::path FileForDay(const std::wstring& day);
    static std::vector<Entry> LoadDay(const std::wstring& day);  // đọc lại file của một ngày

    // Tiện ích (dùng cả trong unit test)
    static bool IsPollCommand(uint8_t cmd) { return cmd == 0x14 || cmd == 0x8D || cmd == 0xAE; }   // [R60] + 174D hỏi định kỳ
    static std::wstring CommandName(uint8_t cmd);
    static std::wstring Hex(const std::vector<uint8_t>& b);
    static std::wstring DescribeReply(const std::vector<uint8_t>& rx);   // "ACK P=00 C=00" / "NAK ... (mã lỗi)"
    static uint8_t CommandOf(const std::vector<uint8_t>& frame);         // mã lệnh trong khung gửi (0xFF nếu không đọc được)
    static std::wstring FormatLine(const Entry& e);                      // một dòng hiển thị

    uint64_t SuppressedCount() const;      // tổng số lần polling bị bỏ qua vì giống trước (test)

private:
    RciTrace() = default;
    void Push(Entry e);                    // gọi khi đang giữ mtx_
    void WriteFile(const Entry& e);        // gọi khi đang giữ mtx_
    void Cleanup();

    std::atomic_bool enabled_{ false };
    mutable std::mutex mtx_;
    std::deque<Entry> ring_;
    uint64_t seq_ = 0;
    uint64_t suppressedTotal_ = 0;
    struct PollState { std::vector<uint8_t> tx, rx; bool ok = false; uint32_t skipped = 0; bool has = false; };
    std::map<uint8_t, PollState> poll_;
    std::ofstream file_;
    std::wstring fileDay_;
    int keepDays_ = 90;
    static constexpr size_t kRingMax = 5000;
};
