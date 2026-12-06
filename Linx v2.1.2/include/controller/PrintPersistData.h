// STRUCT LƯU DỮ LIỆU
#pragma once
#include <string>
#include <cstdint>

// Lưu dữ liệu để in ra sau khi hoàn thành một số tác vụ nhất định
struct PrintPersistData {
	std::string message;    // nội dung in
	uint32_t targetCount = 0;   // số lượng mục tiêu cần đạt được 
	uint32_t printedCount = 0;	// số lượng mục tiêu đã đạt được
	// [2026-12-06 R57] lượt in đang theo dõi: mở lại phần mềm giữa ca vẫn đếm tiếp và tự dừng khi đủ
	bool jobActive = false;
	std::string jobContent;     // nội dung của lượt in (UTF-8)
	std::string jobMessage;     // bản tin trên máy của lượt in
	uint32_t machineCount = 0;  // bộ đếm máy (141D) ứng với printedCount
};