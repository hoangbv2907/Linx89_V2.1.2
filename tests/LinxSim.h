// [2026-12-06] May in gia CO TRANG THAI theo manual MP65969-7 (tach tu ManualFlowTests.cpp de RiskTests dung chung).
#pragma once
#include "FakePrinter.h"
#include <map>
#include <algorithm>
#include <string>

// ---------------- may in gia co trang thai ----------------
struct LinxSim {
    std::mutex m;
    // trang thai may
    uint8_t jetState = 3, printState = 2, pStatus = 0;
    uint32_t errorMask = 0;
    int transitionPolls = 0;          // so lan poll status con lai truoc khi jet xong chuyen trang thai
    bool faultOnStart = false;        // Start Jet -> Fault (jet state 4, P-STATUS 3 Phase Failure)
    bool messageLoaded = true;
    std::string knownMessage = "MSG1";
    bool hasRemoteFields = true;
    std::vector<std::string> msgList{ "MSG1", "MSG2" };   // [R44] ban tin co tren may
    // [R47] Bang remote field; MOI BAN TIN CHI CO 1 FIELD (chi so trong bang, mac dinh 0). 157D tra field cua ban tin dang tai
    std::vector<std::pair<std::string, int>> fieldDefs{ { "RemoteField1", 5 } };
    std::map<std::string, int> msgField;
    int FieldIdxOf(const std::string& msg) const { auto it = msgField.find(msg); return it == msgField.end() ? 0 : it->second; }
    // [2026-12-14 R62] bản tin NHIỀU field: msgFields[msg] = danh sách chỉ số trong fieldDefs (theo thứ tự 157D trả về).
    // Không khai báo -> 1 field như cũ (msgField).
    std::map<std::string, std::vector<int>> msgFields;
    std::vector<std::pair<std::string, int>> FieldsOf(const std::string& msg) const {
        std::vector<std::pair<std::string, int>> v;
        auto it = msgFields.find(msg);
        if (it != msgFields.end()) { for (int i : it->second) v.push_back(fieldDefs[i]); return v; }
        v.push_back(fieldDefs[FieldIdxOf(msg)]);
        return v;
    }
    std::map<std::string, std::string> fieldValues;   // giá trị hiện tại của từng field (158D đã ACK)
    int last158Pairs = 0;                             // số cặp trong lệnh 158D gần nhất đã ACK
    int TotalLen(const std::string& msg) const { int i = FieldIdxOf(msg); return i < (int)fieldDefs.size() ? fieldDefs[i].second : 0; }
    uint32_t counter = 0;             // Message Print Count
    // [2026-12-12 R59] Định dạng THẬT (trace máy in 07/12, 12/12): 141D chỉ trả 4 byte bộ đếm (không có tên).
    // true = kiểu cũ theo tài liệu (4 byte + tên 16 byte) để vẫn test được nhánh so tên bản tin.
    bool countReplyHasName = false;
    // [2026-12-13 R60] 174D Enhanced Error (MP65969-7 Table 2-12): mask1 bit 24/25 = khong tim thay hop muc / dung moi
    bool supportEnhanced = true;
    uint32_t enh1 = 0, enh2 = 0;
    // Start Jet khi muc/dung moi thap (bit 3/4): tai lieu = ACK roi HUY khoi dong (jet van Stopped);
    // nakOnLowFluid = true -> NAK 47/48 (Jet command: Ink/Solvent low)
    bool nakOnLowFluid = false;
    // dieu khien loi
    int statusBadChecksum = 0, statusNak = 0, statusSilent = 0;   // N reply status ke tiep bi loi
    // ghi nhan
    int badFrames = 0;
    std::vector<uint8_t> cmds;
    std::string lastField29, lastField158, lastField158Name, lastLoadName;
    uint32_t lastCountSet = 0xFFFFFFFF; Bytes lastCountName;
    int prints = 0;                   // so ban in THUC TE ke tu lan Start Print gan nhat

    static bool Decode(const Bytes& f, Bytes& body) {
        if (f.size() < 5 || f[0] != 0x1B || (f[1] != 0x02 && f[1] != 0x01)) return false;
        size_t e = RciFindEscEtx(f, 2);
        if (e == std::string::npos) return false;
        body.clear();
        for (size_t i = 2; i < e; ++i) {
            if (f[i] == 0x1B) { ++i; if (i >= e) return false; }
            body.push_back(f[i]);
        }
        size_t a = e + 2;
        if (a >= f.size() || body.empty()) return false;
        uint8_t chk = (f[a] == 0x1B) ? (a + 1 < f.size() ? f[a + 1] : 0) : f[a];
        Bytes cs{ f[1] }; cs.insert(cs.end(), body.begin(), body.end()); cs.push_back(0x03);
        return RciClient::ComputeChecksum(cs) == chk;
    }

    Reply Handle(uint8_t cmd, const Bytes& frame) {
        std::lock_guard<std::mutex> l(m);
        Reply r;
        Bytes body;
        if (!Decode(frame, body)) {            // Table 3-2: 08 Invalid checksum
            ++badFrames;
            r.wire = MakeReply(false, pStatus, 0x08, cmd);
            return r;
        }
        cmds.push_back(cmd);
        Bytes pl(body.begin() + 1, body.end());
        auto ack = [&](const Bytes& d = {}) { r.wire = MakeReply(true, pStatus, 0, cmd, d); };
        auto nak = [&](uint8_t c) { r.wire = MakeReply(false, pStatus, c, cmd); };

        switch (cmd) {
        case 0x14: {   // Printer Status Request
            if (statusSilent > 0) { --statusSilent; r.none = true; break; }
            if (statusNak > 0) { --statusNak; nak(0x51); break; }           // 81 Printer busy
            ack({ jetState, printState, (uint8_t)errorMask, (uint8_t)(errorMask >> 8),
                  (uint8_t)(errorMask >> 16), (uint8_t)(errorMask >> 24) });
            if (statusBadChecksum > 0) { --statusBadChecksum; r.wire.back() ^= 0x01; }
            if (transitionPolls > 0 && --transitionPolls == 0) {
                if (jetState == 1) jetState = 0; else if (jetState == 2) jetState = 3;
            }
            break;
        }
        case 0x0F:     // Start Jet: jet dang chay -> NAK 19 'Jet not idle'
            if (jetState == 0 || jetState == 1) { nak(0x13); break; }
            if ((enh1 & (0x3Fu << 24)) || (enh2 & 0x3u)) { ack(); break; }   // [R60] thieu/sai/het han hop: ACK nhung khong khoi dong
            if (errorMask & 0x18) {                                          // [R60] muc / dung moi thap
                if (nakOnLowFluid) { nak((errorMask & 0x08) ? 0x2F : 0x30); break; }
                ack(); break;                                                // ACK nhung huy khoi dong: jet van 03
            }
            if (faultOnStart) { jetState = 4; pStatus = 3; ack(); break; }
            jetState = 1; transitionPolls = 4; ack();
            break;
        case 0x10:     // Stop Jet: CJ400/8800/8900 thuc hien ca khi dang in
            printState = 2; jetState = 2; transitionPolls = 4; ack();
            break;
        case 0x11:     // Start Print
            if (!messageLoaded) { nak(0x2E); break; }                        // 46 Print command: No message
            if (pStatus != 0) { ack(); break; }                              // ACK nhung khong in (xem P-STATUS)
            if (jetState == 3) { jetState = 1; transitionPolls = 4; }        // jet idle -> tu khoi dong
            printState = 4; prints = 0; ack();
            break;
        case 0x12:     // Stop Print
            printState = 2; ack();
            break;
        case 0x1E: {   // Load Print Message: ten 16 byte + count 2 byte
            std::string nm((const char*)pl.data(), pl.size() < 16 ? pl.size() : 16);
            nm = nm.substr(0, nm.find('\0'));
            lastLoadName = nm;
            if (pl.size() != 18) { nak(0x16); break; }                       // 22 Number of bytes in command
            if (std::find(msgList.begin(), msgList.end(), nm) == msgList.end()) { nak(0x24); break; }   // 36 Unknown message
            knownMessage = nm; messageLoaded = true; ack();
            break;
        }
        case 0x1D: {   // Download Remote Field Data: len16 + data
            if (!messageLoaded) { nak(0x3B); break; }                        // 59 No print message loaded
            if (!hasRemoteFields) { nak(0x3F); break; }                      // 63 No remote fields in message
            if (pl.size() < 2) { nak(0x16); break; }
            size_t n = pl[0] | (pl[1] << 8);
            if (pl.size() != 2 + n) { nak(0x16); break; }
            if ((int)n != TotalLen(knownMessage)) { nak(0x40); break; }                         // 64 Number of remote characters
            lastField29.assign((const char*)pl.data() + 2, n); ack();
            break;
        }
        case 0x61: {   // [R44] Request Data Directory; KHONG hop le khi dang in -> NAK 20
            // [R59] dinh dang THAT: 'M' + so ban tin 2 byte LSB + n x header 41 byte (29 00, size, EHT, width, delay, ten 16, raster 16)
            if (printState != 2) { nak(0x14); break; }
            if (pl.size() != 1) { nak(0x16); break; }
            if (pl[0] != 'M') { ack({ 0 }); break; }
            Bytes d{ 'M', (uint8_t)msgList.size(), (uint8_t)(msgList.size() >> 8) };
            for (const auto& n : msgList) {
                Bytes h(41, 0);
                h[0] = 0x29; h[2] = 88; h[4] = 6;
                std::copy(n.begin(), n.end(), h.begin() + 9);
                const std::string rn = "16 QUALITY";
                std::copy(rn.begin(), rn.end(), h.begin() + 25);
                d.insert(d.end(), h.begin(), h.end());
            }
            ack(d);
            break;
        }
        case 0xAE: {   // [R60] Enhanced Error Request
            if (!supportEnhanced) { nak(0x11); break; }
            ack({ (uint8_t)enh1, (uint8_t)(enh1 >> 8), (uint8_t)(enh1 >> 16), (uint8_t)(enh1 >> 24),
                  (uint8_t)enh2, (uint8_t)(enh2 >> 8), (uint8_t)(enh2 >> 16), (uint8_t)(enh2 >> 24) });
            break;
        }
        case 0x98: {   // [R42] Request Serial Number: 9 byte (8 ky tu + NUL)
            Bytes d{ 'S', 'N', '1', '2', '3', '4', '5', '6', 0 };
            ack(d);
            break;
        }
        case 0x8C: {   // Set Message Print Count: count 4 byte + ten 16 byte
            if (pl.size() != 20) { nak(0x16); break; }
            counter = pl[0] | (pl[1] << 8) | (pl[2] << 16) | ((uint32_t)pl[3] << 24);
            lastCountSet = counter; lastCountName.assign(pl.begin() + 4, pl.end());
            ack();
            break;
        }
        case 0x8D: {   // Request Message Print Count
            Bytes d{ (uint8_t)counter, (uint8_t)(counter >> 8), (uint8_t)(counter >> 16), (uint8_t)(counter >> 24) };
            if (countReplyHasName) { std::string nm = knownMessage; nm.resize(16, '\0'); d.insert(d.end(), nm.begin(), nm.end()); }
            ack(d);
            break;
        }
        case 0x9D: {   // Request Remote Field Data
            if (!hasRemoteFields) { ack({ 0x00 }); break; }
            const auto fl = FieldsOf(knownMessage);   // [R62] mọi field của bản tin hiện hành
            Bytes d{ (uint8_t)fl.size() };
            for (const auto& fd : fl) {
                d.push_back(0x1C);
                std::string nm = fd.first; nm.resize(32, '\0');
                d.insert(d.end(), nm.begin(), nm.end());
                d.push_back((uint8_t)fd.second); d.push_back(1); d.push_back(0); d.push_back(0);
            }
            ack(d);
            break;
        }
        case 0x9E: {   // Send Remote Field Data by Name: n, name\0, data\0 ; sai ten/do dai -> NAK 23
            // [R62] n cặp (tên\0, giá trị\0); một cặp sai tên / độ dài -> NAK 23, KHÔNG field nào bị đổi
            if (pl.size() < 3 || pl[0] == 0) { nak(0x17); break; }
            if (!messageLoaded) { nak(0x3B); break; }
            if (!hasRemoteFields) { nak(0x3F); break; }
            const int n = pl[0];
            std::vector<std::pair<std::string, std::string>> pairs;
            size_t pos = 1;
            auto readZ = [&](std::string& out) {
                for (size_t i = pos; i < pl.size(); ++i)
                    if (pl[i] == 0) { out.assign((const char*)pl.data() + pos, i - pos); pos = i + 1; return true; }
                return false;
            };
            bool okf = true;
            for (int k = 0; k < n && okf; ++k) {
                std::string nm, val;
                okf = readZ(nm) && readZ(val);
                if (okf) pairs.emplace_back(nm, val);
            }
            if (!okf || pos != pl.size()) { nak(0x17); break; }
            const auto fl = FieldsOf(knownMessage);
            for (const auto& p : pairs) {
                bool found = false;
                for (const auto& fd : fl) if (fd.first == p.first && (int)p.second.size() == fd.second) found = true;
                if (!found) okf = false;
            }
            if (!okf) { nak(0x17); break; }
            for (const auto& p : pairs) fieldValues[p.first] = p.second;
            last158Pairs = (int)pairs.size();
            lastField158Name = pairs.front().first;
            lastField158 = pairs.front().second; ack();
            break;
        }
        default:
            nak(0x11);     // 17 Invalid command
        }
        return r;
    }

    // Mo phong n lan in (photocell). Chi in khi jet Running va print state Waiting.
    void Trigger(int n) {
        std::lock_guard<std::mutex> l(m);
        if (jetState == 0 && printState == 4) { counter += n; prints += n; }
    }
    template <class F> auto With(F f) { std::lock_guard<std::mutex> l(m); return f(*this); }
    size_t CmdCount() { std::lock_guard<std::mutex> l(m); return cmds.size(); }
    std::vector<uint8_t> CmdsSince(size_t mark) { std::lock_guard<std::mutex> l(m); return std::vector<uint8_t>(cmds.begin() + mark, cmds.end()); }
    int CountSince(size_t mark, uint8_t c) { int n = 0; for (uint8_t x : CmdsSince(mark)) if (x == c) ++n; return n; }
    // seq xuat hien dung thu tu (bo qua cac lenh xen giua nhu poll)
    bool InOrderSince(size_t mark, const std::vector<uint8_t>& seq) {
        auto v = CmdsSince(mark); size_t k = 0;
        for (uint8_t x : v) if (k < seq.size() && x == seq[k]) ++k;
        return k == seq.size();
    }
};
