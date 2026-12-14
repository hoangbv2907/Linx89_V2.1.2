#pragma once
#include <string>
#include <vector>
#include <cstdint>

std::wstring JoinList(const std::vector<std::wstring>& v, const wchar_t* sep = L", ");
std::wstring DecodePStatus(uint8_t p);
std::wstring DecodeCStatus(uint8_t c);
std::vector<std::wstring> DecodeWarningMask(uint32_t mask);


// [2026-11-18 R35] Danh sách MỌI cảnh báo/lỗi đang có trên máy (P-STATUS, jet fault, warning mask kể cả bit chưa đặt tên)
// để hiển thị trên phần mềm.
std::vector<std::wstring> BuildActiveWarnings(uint8_t pStatus, uint8_t jetState, uint32_t errorMask);

// [2026-11-18 R34] Điều kiện chặn Start Print: trả về lý do (rỗng = được phép in).
// Chặn khi: bình mực/dung môi hết (P-STATUS 7/10), còn lỗi P-STATUS khác chưa xoá, jet fault,
// hoặc warning nghiêm trọng (cover off, dữ liệu hỏng, chưa có message...).
std::wstring CheckPrintBlockers(uint8_t pStatus, uint8_t jetState, uint32_t errorMask);
// [2026-12-13 R60] 174D Enhanced Error (thiếu/sai/hết hạn hộp mực-dung môi...), lý do không khởi động được jet
std::vector<std::wstring> DecodeEnhancedErrors(uint32_t mask1, uint32_t mask2);
std::wstring CheckJetStartBlockers(uint8_t pStatus, uint8_t jetState, uint32_t errorMask);
std::wstring DescribeJetStartNak(uint8_t cStatus);
// [R60] 174D mask1 bit 24-29 + mask2 bit 0-1: máy không khởi động jet
static const uint32_t kJetStartBlockEnh1 = 0x3Fu << 24;
static const uint32_t kJetStartBlockEnh2 = 0x3u;
std::wstring CheckJetStartEnhancedBlockers(uint32_t mask1, uint32_t mask2);
