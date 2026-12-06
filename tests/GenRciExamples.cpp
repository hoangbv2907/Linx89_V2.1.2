// Công cụ sinh ví dụ khung RCI cho RCI_REQUEST_NOTES.md (TX bằng RciClient::BuildFrame, RX bằng MakeReply của bộ test).
// Không phải test; chạy tay khi cần cập nhật ví dụ.
#include "FakePrinter.h"
#include <cstdio>
#include <string>

static void P(const char* label, const Bytes& b) {
    std::printf("%s|", label);
    for (size_t i = 0; i < b.size(); ++i) std::printf(i ? " %02X" : "%02X", b[i]);
    std::printf("\n");
}
static Bytes Name16(const std::string& n) { Bytes b(16, 0); for (size_t i = 0; i < n.size() && i < 15; ++i) b[i] = (uint8_t)n[i]; return b; }
static Bytes Cat(Bytes a, const Bytes& b) { a.insert(a.end(), b.begin(), b.end()); return a; }

int main() {
    // TX
    P("TX14", RciClient::BuildFrame(0x14));
    P("TX8D", RciClient::BuildFrame(0x8D, Name16("")));
    P("TX8C", RciClient::BuildFrame(0x8C, Cat(Bytes{ 0x64, 0, 0, 0 }, Name16(""))));            // SET 100
    P("TX1E", RciClient::BuildFrame(0x1E, Cat(Name16("MSG1"), Bytes{ 0x64, 0x00 })));           // Load MSG1, count 100
    P("TX9D", RciClient::BuildFrame(0x9D));
    Bytes p9e{ 0x01 }; for (char c : std::string("RemoteField1")) p9e.push_back((uint8_t)c); p9e.push_back(0);
    for (char c : std::string("AB   ")) p9e.push_back((uint8_t)c); p9e.push_back(0);
    P("TX9E", RciClient::BuildFrame(0x9E, p9e));
    P("TX11", RciClient::BuildFrame(0x11));
    P("TX12", RciClient::BuildFrame(0x12));
    P("TX0F", RciClient::BuildFrame(0x0F));
    P("TX10", RciClient::BuildFrame(0x10));
    P("TX98", RciClient::BuildFrame(0x98));
    P("TX61", RciClient::BuildFrame(0x61, Bytes{ 'M' }));
    P("TX1B", RciClient::BuildFrame(0x8C, Cat(Bytes{ 0x1B, 0, 0, 0 }, Name16(""))));            // SET 27 (byte 1B -> ESC ESC)
    // RX
    P("RX14_ready", MakeReply(true, 0, 0, 0x14, Bytes{ 0x00, 0x02, 0, 0, 0, 0 }));             // jet chạy, không in
    P("RX14_print", MakeReply(true, 0, 0, 0x14, Bytes{ 0x00, 0x04, 0, 0, 0, 0 }));             // đang in
    P("RX14_inklow", MakeReply(true, 0, 0, 0x14, Bytes{ 0x00, 0x02, 0x08, 0, 0, 0 }));         // Ink Low (bit 3)
    P("RX14_fault", MakeReply(true, 7, 0, 0x14, Bytes{ 0x04, 0x02, 0, 0, 0, 0 }));             // P-STATUS 7, jet fault
    P("RX8D", MakeReply(true, 0, 0, 0x8D, Cat(Bytes{ 0x2A, 0, 0, 0 }, Name16("MSG1"))));       // count 42, MSG1
    P("RXACK11", MakeReply(true, 0, 0, 0x11));
    P("RXACK11_p7", MakeReply(true, 7, 0, 0x11));                                              // ACK nhưng P-STATUS 7
    P("RXACK12", MakeReply(true, 0, 0, 0x12));
    P("RXACK8C", MakeReply(true, 0, 0, 0x8C));
    P("RXNAK0F", MakeReply(false, 0, 0x13, 0x0F));                                             // Jet not idle
    P("RXNAK11", MakeReply(false, 0, 0x2E, 0x11));                                             // No message
    P("RXNAK9E", MakeReply(false, 0, 0x17, 0x9E));                                             // Parameter rejected
    P("RXNAK61", MakeReply(false, 0, 0x14, 0x61));                                             // Print not idle
    Bytes d9d{ 1, 0x1C }; Bytes nm(32, 0); std::string f = "RemoteField1"; std::copy(f.begin(), f.end(), nm.begin());
    d9d.insert(d9d.end(), nm.begin(), nm.end()); d9d.push_back(5); d9d.push_back(1); d9d.push_back(0); d9d.push_back(0);
    P("RX9D", MakeReply(true, 0, 0, 0x9D, d9d));
    P("RX98", MakeReply(true, 0, 0, 0x98, Bytes{ 'S', 'N', '1', '2', '3', '4', '5', '6', 0 }));
    return 0;
}
