// [2026-12-04 R55] Test Debug RCI (RciTrace): tắt thì không ghi, ghi TX/RX + ghi chú ACK/NAK,
// polling (14H / 8DH) chỉ ghi khi dữ liệu đổi, lưu file CSV theo ngày và đọc lại đúng.
// Dữ liệu ghi vào thư mục tạm (build_tests.bat đổi LOCALAPPDATA).
#include <cstdio>
#include <string>
#include <vector>
#include "debug/RciTrace.h"
#include "rci/RciClient.h"

static int g_fail = 0, g_run = 0;
#define CHECK(cond) do { ++g_run; if (!(cond)) { ++g_fail; \
    std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

using Bytes = std::vector<uint8_t>;

static Bytes Ack(uint8_t cmd, Bytes data = {}) {
    Bytes body{ 0x06, 0x00, 0x00, cmd };   // ACK P C CMD
    body.insert(body.end(), data.begin(), data.end());
    Bytes r{ 0x1B };
    r.insert(r.end(), body.begin(), body.end());
    r.push_back(0x1B); r.push_back(0x03);
    Bytes sum(r.begin(), r.end());
    r.push_back(RciClient::ComputeChecksum(sum));
    return r;
}

static size_t CountNew(uint64_t& last) {
    auto v = RciTrace::Instance().Since(last);
    if (!v.empty()) last = v.back().seq;
    return v.size();
}

int main() {
    auto& t = RciTrace::Instance();
    uint64_t last = 0;

    // 1) Tắt: không ghi gì
    const Bytes stTx = RciClient::BuildFrame(0x14);
    t.Record(stTx, Ack(0x14, { 1, 2 }), true, 5);
    CHECK(CountNew(last) == 0);

    // 2) Bật: dòng đánh dấu BẬT
    t.SetEnabled(true);
    CHECK(t.Enabled());
    CHECK(CountNew(last) == 1);

    // 3) Lệnh thường: luôn ghi TX + RX
    const Bytes startTx = RciClient::BuildFrame(0x11);
    t.Record(startTx, Ack(0x11), true, 12);
    t.Record(startTx, Ack(0x11), true, 12);
    {
        auto v = t.Since(last);
        CHECK(v.size() == 4);
        if (v.size() == 4) {
            CHECK(v[0].tx && v[0].cmd == 0x11 && v[0].bytes == startTx.size());
            CHECK(!v[1].tx && v[1].note.find(L"ACK") == 0);
            CHECK(v[1].note.find(L"12 ms") != std::wstring::npos);
            CHECK(RciTrace::CommandName(v[0].cmd).find(L"Start Print") == 0);
            last = v.back().seq;
        }
    }

    // 4) Polling 14H: lần đầu ghi, giống nhau thì bỏ qua, đổi thì ghi kèm số lần bỏ qua
    const uint64_t sup0 = t.SuppressedCount();
    t.Record(stTx, Ack(0x14, { 1, 2 }), true, 3);
    CHECK(CountNew(last) == 2);
    for (int i = 0; i < 5; ++i) t.Record(stTx, Ack(0x14, { 1, 2 }), true, 3);
    CHECK(CountNew(last) == 0);
    CHECK(t.SuppressedCount() - sup0 == 5);
    t.Record(stTx, Ack(0x14, { 1, 3 }), true, 3);
    {
        auto v = t.Since(last);
        CHECK(v.size() == 2);
        if (v.size() == 2) CHECK(v[0].note.find(L"bỏ qua 5 lần") != std::wstring::npos);
        if (!v.empty()) last = v.back().seq;
    }

    // 5) Polling 8DH độc lập với 14H; timeout (không có trả lời) luôn được ghi là lỗi
    const Bytes pcTx = RciClient::BuildFrame(0x8D, { 0 });
    t.Record(pcTx, Ack(0x8D, { 10 }), true, 4);
    t.Record(pcTx, Ack(0x8D, { 10 }), true, 4);
    t.Record(pcTx, Ack(0x8D, { 11 }), true, 4);
    CHECK(CountNew(last) == 4);
    t.Record(pcTx, {}, false, 3000);
    {
        auto v = t.Since(last);
        CHECK(v.size() == 2);
        if (v.size() == 2) CHECK(v[1].note.find(L"LỖI") != std::wstring::npos);
        if (!v.empty()) last = v.back().seq;
    }

    // 6) NAK: hiện mã lỗi
    Bytes nak = Ack(0x1E, { 23 });
    nak[1] = 0x15;
    CHECK(RciTrace::DescribeReply(nak).find(L"NAK") == 0);
    CHECK(RciTrace::DescribeReply(nak).find(L"mã lỗi=23") != std::wstring::npos);

    // 7) Tắt: không ghi nữa; file hôm nay đọc lại đủ dòng
    t.SetEnabled(false);
    CHECK(!t.Enabled());
    CHECK(CountNew(last) == 1);   // dòng TẮT
    t.Record(startTx, Ack(0x11), true, 1);
    CHECK(CountNew(last) == 0);

    auto days = RciTrace::ListDays();
    CHECK(!days.empty());
    if (!days.empty()) {
        auto rows = RciTrace::LoadDay(days.front());
        size_t tx = 0, rx = 0;
        bool hasHex = false, hasOff = false;
        for (const auto& e : rows) {
            if (e.bytes > 0 && e.tx) ++tx;
            if (e.bytes > 0 && !e.tx) ++rx;
            if (e.cmd == 0x11 && e.tx && e.hex == RciTrace::Hex(startTx)) hasHex = true;
            if (e.note.find(L"TẮT") != std::wstring::npos) hasOff = true;
        }
        CHECK(tx >= 7 && rx >= 6);   // 2 start + 2 status + 3 count (TX); RX timeout rỗng không tính byte
        CHECK(hasHex);
        CHECK(hasOff);
    }

    std::printf("RciTraceTests: %d checks, %d failed\n", g_run, g_fail);
    return g_fail ? 1 : 0;
}
